// SPDX-License-Identifier: GPL-2.0-or-later
// neo98-headless: Windows without a window, for the tests. Its picture is in
// memory (tools/host_headless/output.h), and its input comes from
// NEO98_HOST_INPUT (tools/host_headless/script.h).
// The host adapter reaches the runtime's host service methods, as
// tools/neo98_linux.cpp does.
#define private public
#include "../src/x86_app.h"
#undef private
#include "linux_session.h"
#include "host_audio.h"
#include "host_gpu.h"
#include "host_devices/service.h"
#include "host_headless/output.h"
#include "host_headless/script.h"
#include <algorithm>
#include <thread>
namespace
{
volatile sig_atomic_t interrupted = 0;
void Signal(int) { interrupted = 1; }
struct SessionEnd { bool requested = false; };
void EndSession(void *context, X86::Application &, unsigned, unsigned) { static_cast<SessionEnd *>(context)->requested = true; }

bool WritePng(const std::string &path, const HostHeadless::Frame &frame)
{
    std::vector<uint32_t> rows(size_t(frame.width) * frame.height);
    for (unsigned y = 0; y < frame.height; ++y)
        memcpy(&rows[size_t(y) * frame.width], frame.pixels + size_t(y) * frame.stride, frame.width * 4);
    FILE *file = fopen(path.c_str(), "wb");
    if (!file) return false;
    CrashFiles::FileSink sink(file);
    const bool okay = CrashReport::WritePng(sink, reinterpret_cast<const unsigned char *>(rows.data()), int(frame.width), int(frame.height));
    fclose(file);
    return okay;
}
} // namespace

int main(int argc, char **argv)
{
    LinuxHost::Options options;
    if (!LinuxHost::Parse(argc, argv, options)) { LinuxHost::Help(true); return 2; }
    if (!options.state_save.empty() || !options.state_load.empty())
    { fprintf(stderr, "--state-save and --state-load are available in neo98-host only.\n"); return 2; }
    if (options.help) { LinuxHost::Help(true); return 0; }
    signal(SIGINT, Signal);
    signal(SIGTERM, Signal);
    // NEO98_HEADLESS_OUTPUT=image:WIDTHxHEIGHT: the size of the picture.
    unsigned frame_width = 1024, frame_height = 768;
    if (const char *chosen = getenv("NEO98_HEADLESS_OUTPUT"))
        if (sscanf(chosen, "image:%ux%u", &frame_width, &frame_height) != 2 || frame_width < 320 || frame_height < 200 ||
            frame_width > 7680 || frame_height > 4320)
        { fprintf(stderr, "NEO98_HEADLESS_OUTPUT needs image:WIDTHxHEIGHT\n"); return 2; }
    std::vector<uint32_t> picture(size_t(frame_width) * frame_height);
    const HostHeadless::Frame frame{picture.data(), frame_width, frame_height, frame_width};
    fprintf(stderr, "NEO98 HEADLESS output image %ux%u\n", frame_width, frame_height);
    // Sound and controllers through SDL, without its video.
    if (SDL_Init(SDL_INIT_EVENTS)) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    struct Sdl { ~Sdl() { SDL_Quit(); } } sdl;
    HostDeviceService::Service hardware;
    hardware.Install();
    static LinuxHost::Session session(argc, argv, options);
    struct SessionCleanup { LinuxHost::Session &session; ~SessionCleanup() { session.Stop(); } } session_cleanup{session};
    static SessionEnd session_end;
    X86::Application::SetSessionEndHook(&session_end, EndSession);
    static HostAudio::Device audio;
    audio.Install();
    X86::Application::SetGpuBackend(HostGpu::Install());
    if (!session.Start(true, {}, [](X86::Application &, const unsigned short *) { return 0; }))
        return session.forwarded ? 0 : 1;
    X86::Application::SetRefreshRate(HostRefresh::Guest(options.refresh, HostRefresh::MonitorOr(60)));
    if (options.refresh != HostRefresh::Usual)
        fprintf(stderr, "NEO98 HEADLESS refresh choice=%s guest=%u monitor=%u\n", HostRefresh::Text(options.refresh).c_str(),
                X86::Application::RefreshHertz(), HostRefresh::MonitorOr(60));
    User::ShowPointer(true);

    HostHeadless::Script script;
    auto shot = [&](const std::string &path) {
        User::Render();
        int width = 800, height = 600;
        const auto *pixels = reinterpret_cast<const uint32_t *>(session.app->ConsolePixels());
        if (!pixels)
        {
            User::PixelsSize(width, height);
            pixels = reinterpret_cast<const uint32_t *>(User::Pixels());
        }
        HostHeadless::Draw(frame, pixels, HostHeadless::Place(unsigned(width), unsigned(height), frame.width, frame.height));
        return WritePng(path, frame);
    };

    const unsigned language = HostKeymap::Language();
    const auto start = std::chrono::steady_clock::now();
    bool expired = false, running = true;
    while (running && !interrupted && !session.Finished())
    {
        hardware.Pump(*session.app, true);
        const bool idle = session.app->Pump(8) == X86::Application::Idle;
        User::Render();
        if (!script.Pump(*session.app, language, shot)) running = false;
        unsigned flags = 0, code = 0;
        if (session_end.requested || X86::Application::SessionCommitted(flags, code)) running = false;
        if (options.seconds && std::chrono::steady_clock::now() - start >= std::chrono::seconds(options.seconds)) { expired = true; break; }
        // Nothing to run: a few milliseconds, for the guest's timers.
        if (idle || X86::Application::SessionWaitingForInput()) std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    if (expired || !options.quiet) session.Describe();
    if (!options.screenshot.empty() && !shot(options.screenshot)) return 1;
    if (session.app->Status() == X86::Application::Failed) { fprintf(stderr, "%s\n", session.app->Error()); session.Report("guest-failed"); }
    if (interrupted) return 130;
    if (expired) return 124;
    // Ended by the script or Windows' own shutdown: 0; otherwise the
    // program's code, as the other hosts answer.
    return running ? session.Result() : 0;
}

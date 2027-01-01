// SPDX-License-Identifier: GPL-2.0-or-later
// yd-automation: lets a language model drive the session, as yesterdesk-9x does
// (yesterdesk-shared/automation). Started by session/supervisor.c with the command
// for Wine. What is in the windows it asks automation.exe (automation.c), which
// runs only while a model has the session or asks for it.
#include "../../yesterdesk-shared/automation/session.h"
#include <gio/gdesktopappinfo.h>
#include <climits>
#include <deque>
#include <memory>
#include <unistd.h>

namespace
{
using namespace LinuxAutomation;
std::string wine, folder;
bool wide; // the prefix has programs of both kinds, 32 and 64 bits

std::string Line(const std::string &text)
{
    std::string out;
    for (const char c : text) out += c == '\n' ? "\\n" : c == '\\' ? "\\\\" : std::string(1, c);
    return out;
}
std::string Text(const char *line)
{
    std::string out;
    for (; *line; ++line) out += *line == '\\' && line[1] ? (*++line == 'n' ? '\n' : *line) : *line;
    return out;
}
// One automation.exe. Its answers come in the order of the requests.
struct Agent
{
    GSubprocess *program = nullptr;
    GDataInputStream *reads = nullptr;
    std::deque<Then> waiting;
    ~Agent() { g_clear_object(&reads); g_clear_object(&program); }
};
std::shared_ptr<Agent> agents[2]; // [1]: for programs of the other kind
// Nobody has the session now.
void Quit()
{
    for (auto &each : agents) if (each) { g_output_stream_close(g_subprocess_get_stdin_pipe(each->program), nullptr, nullptr); each.reset(); }
}
void Read(const std::shared_ptr<Agent> &agent)
{
    g_data_input_stream_read_line_async(agent->reads, G_PRIORITY_DEFAULT, nullptr, [](GObject *from, GAsyncResult *result, gpointer data) {
        const std::unique_ptr<std::shared_ptr<Agent>> held(static_cast<std::shared_ptr<Agent> *>(data));
        const std::shared_ptr<Agent> agent = *held;
        char *line = g_data_input_stream_read_line_finish(G_DATA_INPUT_STREAM(from), result, nullptr, nullptr);
        if (!line)
        {
            // It ended, or Windows did.
            bool lost = false;
            for (auto &each : agents) if (each == agent) { each.reset(); lost = true; }
            for (const Then &then : std::exchange(agent->waiting, {})) then("error: the program does not answer");
            if (lost) Permitted("error: Windows is starting again");
            return;
        }
        const std::string said = Text(line);
        g_free(line);
        if (said == "!allow") Decided(true);
        else if (said == "!no") { Decided(false); Quit(); }
        else if (!agent->waiting.empty()) { const Then then = std::move(agent->waiting.front()); agent->waiting.pop_front(); then(said); }
        Read(agent);
    }, new std::shared_ptr<Agent>(agent));
}
bool Send(int which, const std::string &what, unsigned h, int a, int b, const std::string &text, Then then)
{
    auto &agent = agents[which];
    if (!agent)
    {
        const std::string program = folder + (wide && !which ? "/automation64.exe" : "/automation.exe");
        GSubprocess *started = g_subprocess_new(GSubprocessFlags(G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE), nullptr, wine.c_str(), program.c_str(), nullptr);
        if (!started) { then(Starting); return false; }
        agent = std::make_shared<Agent>();
        agent->program = started;
        agent->reads = g_data_input_stream_new(g_subprocess_get_stdout_pipe(started));
        Read(agent);
    }
    char number[16];
    snprintf(number, sizeof number, "%x", h);
    const std::string line = Line(what) + "\t" + number + "\t" + std::to_string(a) + "\t" + std::to_string(b) + "\t" + Line(text) + "\n";
    agent->waiting.push_back(std::move(then));
    return g_output_stream_write_all(g_subprocess_get_stdin_pipe(agent->program), line.data(), line.size(), nullptr, nullptr, nullptr);
}
bool Tell(const std::string &what, const std::string &text = "", int a = 0) { return Send(0, what, 0, a, 0, text, [](const std::string &) {}); }
void Ask(const std::string &what, const Call &call, const Then &then)
{
    Send(0, what, call.h, call.a, call.b, call.text, [=](const std::string &said) {
        if (said == "!other") Send(1, what, call.h, call.a, call.b, call.text, then); else then(said);
    });
}
void Act(const Call &call, const Then &then)
{
    if (call.what != "linux") return Ask(call.what, call, then);
    // The id of a .desktop file with or without the ending, or a command.
    GAppInfo *app = G_APP_INFO(g_desktop_app_info_new(call.text.c_str()));
    if (!app) app = G_APP_INFO(g_desktop_app_info_new((call.text + ".desktop").c_str()));
    if (!app) app = g_app_info_create_from_commandline(call.text.c_str(), nullptr, G_APP_INFO_CREATE_NONE, nullptr);
    const bool started = app && g_app_info_launch(app, nullptr, nullptr, nullptr);
    g_clear_object(&app);
    then(started ? "ok" : "error: the program could not be started");
}
void Find(const Call &call, const std::function<void(const Place *)> &then)
{
    Ask("@" + call.what, call, [then](const std::string &said) {
        Place place{}; int click = 0;
        if (sscanf(said.c_str(), "%d %d %d", &place.x, &place.y, &click) != 3) return then(nullptr);
        place.click = click;
        then(&place);
    });
}
bool Question(bool on)
{
    std::string text;
    if (on) { text = std::string(Title) + "\n"; for (const char *each : Asks) text += std::string(each) + "\n"; text += Countdown(); }
    const bool sent = Tell("question", text);
    if (!on) Quit();
    return sent;
}
// The robot stays above windows that come later.
gboolean Raise(gpointer)
{
    while (XPending(LinuxRobot::display))
    {
        XEvent event; XNextEvent(LinuxRobot::display, &event);
        if (event.type == VisibilityNotify && event.xvisibility.window == LinuxRobot::window && event.xvisibility.state != VisibilityUnobscured)
            XRaiseWindow(LinuxRobot::display, LinuxRobot::window);
    }
    XFlush(LinuxRobot::display);
    return G_SOURCE_CONTINUE;
}
}

int main(int count, char **arguments)
{
    char own[PATH_MAX] = {};
    if (count != 2 || readlink("/proc/self/exe", own, sizeof own - 1) < 0 || !(LinuxRobot::display = XOpenDisplay(nullptr))) return 2;
    wine = arguments[1];
    folder = std::string(own).substr(0, std::string(own).rfind('/'));
    const char *prefix = getenv("WINEPREFIX");
    wide = prefix && g_file_test((std::string(prefix) + "/drive_c/windows/syswow64").c_str(), G_FILE_TEST_IS_DIR);
    signal(SIGPIPE, SIG_IGN); // Windows may end at any time
    tell = [](const char *text) { return Tell("start", text); };
    bye = [](const char *text) { Tell("end", text); Quit(); }; // the balloon stays in the tray
    question = Question; spot = Find; act = Act;
    ding = [] { Tell("ding"); };
    counted = [] { Tell("count", Countdown()); };
    // The robot rests when nobody uses it: then there is no automation.exe to start for it.
    busy = [](bool on) {
        static guint above = 0;
        if (on == bool(above)) return;
        if (on) above = g_timeout_add(200, Raise, nullptr); else g_source_remove(std::exchange(above, 0));
        if (on || agents[0]) Tell("busy", "", on);
    };
    LinuxRobot::sound = [] { Tell("clicked"); };
    Serve();
    g_main_loop_run(g_main_loop_new(nullptr, FALSE));
}

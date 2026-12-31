// SPDX-License-Identifier: GPL-2.0-or-later
// The host side of the sound system: one SDL audio device that pulls frames
// out of the mixer of src/sound.h.
// src/ knows nothing about SDL, exactly as with the screen and the crash
// report. The mixer asks for four things and this header answers them: open
// the device when the first source opens it, close it, and keep Render out of
// the mixer while a guest thread changes a source. The callback takes the same
// lock. A thread of its own opens and closes the device: a sound server takes
// up to a fifth of a second for that, and the desktop would stand still.
// The device is opened at the one output format of the mixer, 44.100 frames a
// second in 16-bit stereo, and never reopened: a program that plays two
// sounds at two rates finds one device, because the mixer converts.
//
#pragma once
#include "../src/sound.h"
#include <SDL.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <pthread.h>
#include <thread>
// Only macOS asks for a permission before the microphone opens; Linux opens
// it at once (PulseAudio, PipeWire or ALSA through SDL). Defining
// NEO98_MICROPHONE_WITHOUT_PERMISSION compiles the Linux path on a Mac, for a
// check of the branch that the Mac never runs.

namespace HostAudio
{
// The microphone of the host, the wave input of the sound card
// (src/sound.h, Sound::Input). It is an SDL capture device at the one input
// format of the ring, mono 16 bit at 44.100 Hz; SDL converts from whatever
// the hardware samples. The device is opened at the first waveInStart of a
// program and closed with the last waveInClose, never before, so macOS asks
// for the microphone only when a program records. On macOS the permission is
// asked first (tools/host_microphone_mac.mm); a refusal leaves the device
// to Windows and it records silence.
// NEO98_TEST_MICROPHONE puts the test device of src/sound_microphone.cpp in
// its place, and then this class never touches SDL: tests do not open the
// real microphone.
class Microphone
{
  public:
    void Install()
    {
        if (const char *test = getenv("NEO98_TEST_MICROPHONE"); test && *test)
        {
            Sound::SetInput(Sound::Input{});
            return;
        }
        Sound::Input input;
        input.owner = this;
        input.Present = [](void *owner) { return ((Microphone *)owner)->Present(); };
        input.Start = [](void *owner) { return ((Microphone *)owner)->Start(); };
        input.Poll = [](void *owner) { return ((Microphone *)owner)->Poll(); };
        input.Stop = [](void *owner) { ((Microphone *)owner)->Stop(); };
        input.Lock = [](void *owner) { ((Microphone *)owner)->Hold(true); };
        input.Unlock = [](void *owner) { ((Microphone *)owner)->Hold(false); };
        Sound::SetInput(input);
    }
    ~Microphone() { Stop(); }

  private:
    static constexpr unsigned BlockFrames = 512;
    SDL_AudioDeviceID device = 0;
    // The device count of SDL, asked at most every two seconds: Windows asks
    // waveInGetNumDevs often, and a microphone that is plugged in counts at
    // the next question after that.
    int count = 0;
    unsigned counted = 0;
    bool counted_once = false;

    bool Audio()
    {
        if (SDL_WasInit(SDL_INIT_AUDIO)) return true;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        {
            fprintf(stderr, "SDL audio: %s\n", SDL_GetError());
            return false;
        }
        return true;
    }
    bool Present()
    {
        if (device) return true;
        const unsigned now = SDL_GetTicks();
        if (!counted_once || now - counted > 2000)
        {
            counted_once = true;
            counted = now;
            // Counting reads the device list of the system; it opens nothing,
            // so macOS does not ask for the permission here. A driver that
            // cannot list its devices answers -1 and may still have one.
            count = Audio() ? SDL_GetNumAudioDevices(1) : 0;
        }
        return count != 0;
    }
    unsigned Start()
    {
        if (device) return Sound::InputRunning;
#ifdef NEO98_MICROPHONE_PERMISSION
        // The dummy driver of the tests (SDL_AUDIODRIVER=dummy) has no
        // hardware behind it and needs no permission, so a test never makes
        // macOS ask.
        if (!Dummy())
            switch (HostMicrophone::Current())
            {
            case HostMicrophone::Granted: break;
            case HostMicrophone::Undetermined: HostMicrophone::Ask(); return Sound::InputWaiting;
            default: return Sound::InputDenied;
            }
#endif
        return Open();
    }
    bool Dummy()
    {
        if (!Audio()) return false;
        const char *driver = SDL_GetCurrentAudioDriver();
        return driver && !strcmp(driver, "dummy");
    }
    unsigned Poll()
    {
#ifdef NEO98_MICROPHONE_PERMISSION
        switch (HostMicrophone::Answer())
        {
        case HostMicrophone::Granted: return Open();
        case HostMicrophone::Undetermined: return Sound::InputWaiting;
        default: return Sound::InputDenied;
        }
#else
        return Open();
#endif
    }
    unsigned Open()
    {
        if (device) return Sound::InputRunning;
        if (!Audio()) return Sound::InputFailed;
        SDL_AudioSpec want{}, have{};
        want.freq = Sound::InputRate;
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = BlockFrames;
        want.callback = [](void *, unsigned char *stream, int bytes) {
            Sound::Microphone::Push((const short *)stream, (unsigned)bytes / 2);
        };
        device = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0);
        if (!device)
        {
            fprintf(stderr, "SDL microphone: %s\n", SDL_GetError());
            return Sound::InputFailed;
        }
        SDL_PauseAudioDevice(device, 0);
        fprintf(stderr, "NEO98 MICROPHONE driver=%s rate=%d channels=%u frames=%u\n",
                SDL_GetCurrentAudioDriver(), have.freq, have.channels, have.samples);
        return Sound::InputRunning;
    }
    void Stop()
    {
        if (!device) return;
        SDL_CloseAudioDevice(device);
        device = 0;
    }
    void Hold(bool lock)
    {
        if (!device) return;
        if (lock) SDL_LockAudioDevice(device);
        else SDL_UnlockAudioDevice(device);
    }
};

class Device
{
  public:
    // Registers this device with the mixer. Nothing is opened yet; the first
    // source that wants to play opens it. The microphone comes with it.
    void Install()
    {
        static Microphone microphone;
        microphone.Install();
        Sound::Output output;
        output.owner = this;
        output.Start = [](void *owner) { return ((Device *)owner)->Start(); };
        output.Stop = [](void *owner) { ((Device *)owner)->Stop(); };
        output.Lock = [](void *owner) { ((Device *)owner)->Hold(true); };
        output.Unlock = [](void *owner) { ((Device *)owner)->Hold(false); };
        output.block = BlockFrames;
        Sound::SetOutput(output);
    }
    ~Device() { Stop(); }
    // An open device wakes the sound server and this program hundreds of
    // times a second, with nothing to play too.
    void Rest()
    {
        if (wanted && !getenv("NEO98_AUDIO_TAP") && Sound::Shared().Quiet() > 5 * Sound::OutputRate) Want(false);
    }

  private:
    // What the device takes out of the mixer per callback: 1024 frames, 23
    // milliseconds. The play cursor of a DirectSound buffer moves in these
    // steps and its write cursor lies this far ahead (src/x86_dsound_vxd.cpp).
    static constexpr unsigned BlockFrames = 1024;
    SDL_AudioDeviceID device = 0;
    FILE *tap = nullptr;
    std::recursive_mutex mixing;
    std::thread keeper;
    std::mutex lock;
    std::condition_variable change;
    std::atomic<bool> wanted{false};
    bool leaving = false, refused = false;

    void Want(bool now)
    {
        { std::lock_guard<std::mutex> hold(lock); wanted = now; }
        change.notify_one();
    }
    bool Start()
    {
        if (wanted) return true;
        // One failure is enough: a machine without an audio device should not
        // be asked again at every waveOutOpen.
        if (refused) return false;
        if (!keeper.joinable())
        {
            // The first time the answer counts.
            if (!Open()) { refused = true; return false; }
            wanted = true;
            // Signals are for the threads that know what to do with them.
            sigset_t all, before;
            sigfillset(&all);
            pthread_sigmask(SIG_SETMASK, &all, &before);
            keeper = std::thread([this] { Keep(); });
            pthread_sigmask(SIG_SETMASK, &before, nullptr);
        }
        else Want(true);
        return true;
    }
    void Keep()
    {
        std::unique_lock<std::mutex> hold(lock);
        while (!leaving)
        {
            if (wanted == (device != 0)) { change.wait(hold); continue; }
            const bool open = wanted;
            hold.unlock();
            if (!open) Close();
            else if (!Open())
                // The sound server is gone. Programs wait for the end of their
                // sounds, so these pass unheard until it is back.
                for (unsigned i = 0; i < Sound::OutputRate / BlockFrames && wanted; ++i)
                {
                    short unheard[BlockFrames * Sound::OutputChannels];
                    { std::lock_guard<std::recursive_mutex> own(mixing); Sound::Shared().Render(unheard, BlockFrames); }
                    std::this_thread::sleep_for(std::chrono::microseconds(1000000ull * BlockFrames / Sound::OutputRate));
                }
            hold.lock();
        }
    }
    bool Open()
    {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        {
            fprintf(stderr, "SDL audio: %s\n", SDL_GetError());
            return false;
        }
        SDL_AudioSpec want{}, have{};
        want.freq = Sound::OutputRate;
        want.format = AUDIO_S16SYS;
        want.channels = Sound::OutputChannels;
        want.samples = BlockFrames;
        want.userdata = this;
        want.callback = [](void *self, unsigned char *stream, int bytes) {
            std::lock_guard<std::recursive_mutex> own(((Device *)self)->mixing);
            Sound::Shared().Render((short *)stream,
                                   (unsigned)bytes / (2 * Sound::OutputChannels));
            if (auto *tap = ((Device *)self)->tap) fwrite(stream, 1, (size_t)bytes, tap);
        };
        // NEO98_AUDIO_TAP=<file> keeps a copy of every frame the device plays,
        // 16-bit stereo at 44.100 Hz without a header: the proof of what a
        // program sounded like in the host.
        if (const char *path = getenv("NEO98_AUDIO_TAP"); path && !tap)
            if ((tap = fopen(path, "wb"))) setvbuf(tap, nullptr, _IONBF, 0);
        device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (!device)
        {
            fprintf(stderr, "SDL audio: %s\n", SDL_GetError());
            return false;
        }
        SDL_PauseAudioDevice(device, 0);
        if (getenv("NEO98_AUDIO_TAP") || getenv("NEO98_TRACE_AUDIO"))
            fprintf(stderr, "NEO98 AUDIO driver=%s rate=%d channels=%u frames=%u\n",
                    SDL_GetCurrentAudioDriver(), have.freq, have.channels, have.samples);
        return true;
    }
    void Close()
    {
        SDL_CloseAudioDevice(device);
        device = 0;
    }
    void Stop()
    {
        if (keeper.joinable())
        {
            { std::lock_guard<std::mutex> hold(lock); leaving = true; }
            wanted = false;
            change.notify_one();
            keeper.join();
            leaving = false;
        }
        if (device) Close();
        if (tap) fclose(tap);
        tap = nullptr;
    }
    void Hold(bool keep)
    {
        if (keep) mixing.lock();
        else mixing.unlock();
    }
};
} // namespace HostAudio

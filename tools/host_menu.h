// SPDX-License-Identifier: GPL-2.0-or-later
// The menu of Neo98: a bar in windowed mode, the menu of a tray icon in the
// desktop session (tools/host_menu_linux.h, tools/host_tray_linux.h). It only
// queues requests; the main loop of tools/neo98_linux.cpp takes them out.
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace HostMenu
{
enum class Action
{
    Reboot,       // Machine > Restart; value 1 for Restart in safe mode
    Report,       // Machine > Write crash report
    InsertCdrom,  // Machine > Mount ISO, CUE, NRG or folder as CD-ROM...; path set
    EjectCdrom,   // Machine > Eject CD-ROM
    ChooseDriveD, // Machine > Choose drive D:...; path set
    ComPort,      // Machine > Serial ports > COMn...; value 1 to 4, path the endpoint (empty: none)
    Scale,        // View > Scale 1x/2x; value 1 or 2
    Fullscreen,   // View > Fullscreen
    FrameLimit,   // View > Frame rate limit; HostRefresh::Monitor, a number or NoLimit (tools/host_refresh.h)
    RefreshRate,  // View > Refresh rate; value in Hz, 0 for the rate of the monitor (tools/host_refresh.h)
    Seamless, // View > Seamless
    SeamlessTaskbar, // View > Taskbar in seamless mode
    SeamlessWindows, // View > One Mac window per guest window
    SeamlessIcons,   // View > Show desktop icons
    WheelFocus,      // Machine > Mouse wheel scrolls the focused window
    SeamlessDock,    // View > One Dock icon per program
    StartMenu,       // Window > Start menu: opens the Start menu of the guest's shell
    GuestWindow,     // Window > a window of the guest; value is its HWND
    NetworkListen, // Network > Allow LAN connections
    Network,      // Network > Internet connected; value 1 plugs the cable in, 0 pulls it
    Wifi,         // Network > Wi-Fi in Windows; value 1 shows the Mac's wireless adapter in Windows
    Quit,         // Neo98 > Quit Neo98
    Open, // File > Open program...; path set (docs/BUILDING.md)
    DosSettings,  // File > DOS program settings; path set
    Preferences,  // NEO98 > Settings...
    MouseRelease, // Machine > Release mouse (Ctrl+Option)
    CtrlAltDelete, // Machine > Send Ctrl+Alt+Delete
    SendKey,      // Machine > Send key; value is the number of the key in tools/host_send_key.h
    Minimize,     // Window > Minimize (Cmd+M)
    Pause, // Machine > Pause (Cmd+Shift+P): stops the whole machine and lets it go on
    PauseUnfocused, // Machine > Pause when Neo98 loses focus
    Edit,         // Edit > Cut, Copy, Paste; value is the key the guest gets with Ctrl ('X', 'C', 'V')
    Microphone, // Machine > Microphone in Windows; value 1 gives Windows the host's microphone
    SoundFont,       // Machine > MIDI instruments; path the SoundFont file or HostSoundFont::IncludedName, empty for the built-in tones
    ExtraSoundFont,  // the same menu, the SoundFont of User Bank 1; empty for none
};
struct Request
{
    Action action;
    int value = 0;
    std::string path;
};
// What the menu shows as checked, enabled or as information.
struct State
{
    int scale = 1;
    unsigned frame_limit = 0; // the most pictures a second of a game (0: the display's rate)
    unsigned refresh = 60, monitor_refresh = 60; // the chosen refresh rate (0: the monitor's), and the monitor's
    bool fullscreen = false;
    bool seamless = false, seamless_taskbar = false, seamless_windows = true, seamless_icons = false, seamless_dock = true;
    bool wheel_focus = false;
    // The windows of the guest that have no Mac window of their own in the
    // seamless view (minimized ones, or all of them in one layer): HWND and
    // title, listed in the menu "Window".
    std::vector<std::pair<unsigned, std::string>> guest_windows;
    std::string dos_program; // settings target of the active DOS window
    std::string cdrom;   // host path behind the CD-ROM drive, empty without one
    char cdrom_letter = 0;
    std::string drive_d; // host path behind D:, empty without one
    std::string com[4]; // the endpoint of COM1 to COM4, empty without one
    // The guest holds the mouse (1), or the user let it go and a press in the
    // window takes it back (2); 0 otherwise. The menu bar names the keys.
    int mouse = 0;
    bool paused = false; // the machine stands
    bool pause_unfocused = false; // it pauses by itself while another application is in front
    std::string net_listen = "127.0.0.1";
    bool online = true;      // the network cable of the guest's card
    bool wifi = false;       // Windows sees the Mac's wireless adapter (tools/host_devices)
    bool microphone = true;  // Windows sees the host's microphone as its recording device (src/sound.h)
    std::string soundfont;   // the SoundFont MIDI plays with (tools/host_soundfont.h, Choose), empty for the built-in tones
    bool soundfont_included = false; // the package carries a SoundFont, so the menu offers it
    std::string soundfont_kept; // the one the settings name, also while its file is missing
    std::string extra_soundfont, extra_soundfont_kept; // the same for User Bank 1, empty for none
    std::string address;     // the card's address as the guest sees it, empty without one
};

bool Install();
bool Installed();
void Update(const State &state);
void Pump();
// The next queued request, oldest first.
bool Next(Request &request);
void Notice(const char *title, const char *message);
// A question with up to three buttons, the first one the default. `answer`
// gets the number of the button later, out of Pump, and never where nobody
// can see the question.
void Ask(const char *title, const char *message, const std::vector<std::string> &buttons, const std::function<void(int)> &answer);
// A page in the browser of the host.
void OpenPage(const char *address);
bool Activate();

// Test switches. Perform triggers the item named `name` as a click does;
// `path` stands in for the answer of the file dialog. Describe lists the
// menu, one line per item.
bool Perform(const char *name, const char *path);
std::string Describe();
} // namespace HostMenu

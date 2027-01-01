// SPDX-License-Identifier: GPL-2.0-or-later
// The Control Panel of Windows as the settings of the Linux session
// (docs/DESKTOP-SESSION.md, "Control Panel"). Two kinds:
//   of the session   mouse, keyboard, monitor, power, proxy, sounds: X11 and the
//                    toolkits forget them, so what Windows has is set at the start
//   of the computer  clock, time zone, name: Windows has those of Linux, and a
//                    change in Windows is made in Linux by a command in a
//                    terminal, which asks for the password; refused, Windows
//                    gets the one of Linux back
#pragma once
#include "host_clock_linux.h"
#include "host_keymap_machine.h"
#include "host_layout_linux.h"
#include "host_registry.h"
#include "host_types_linux.h"
#include "linux_proxy.h"
#include "../src/user.h"
#include "../src/user_settings.h"
#include "../src/x86_app.h"
#include <SDL.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
// Taken away after Xlib.h by an earlier header; those of the extensions need it.
#define Status int
#include <X11/XKBlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/dpms.h>
#include <X11/extensions/scrnsaver.h>
#undef Status
#include "../src/neo98_hardware.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <gio/gio.h>
#include <glob.h>
#include <locale.h>
#include <map>
#include <set>
#include <sstream>
#include <utility>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <vector>
namespace LinuxControl
{
enum Root { User = 1, Machine = 2, Config = 5 };
inline std::string Text(Root root, const std::string &path, const char *name)
{
    auto &store = Registry::System();
    unsigned key = 0; bool created = false; const Registry::Value *value = nullptr;
    if (store.Open(store.roots[root], path.c_str(), false, key, created) || store.Query(key, name, value) || !value->data) return "";
    if (value->type == 4 && value->size >= 4) { unsigned number; memcpy(&number, value->data, 4); return std::to_string(number); }
    const char *text = reinterpret_cast<const char *>(value->data);
    return value->type == 1 || value->type == 2 ? std::string(text, strnlen(text, value->size)) : "";
}
inline int Number(Root root, const std::string &path, const char *name, int without)
{
    const std::string text = Text(root, path, name);
    return text.empty() ? without : atoi(text.c_str());
}
// XKB names of the layouts Windows 98 has.
inline const std::map<std::string, const char *> &Layouts()
{
    static const std::map<std::string, const char *> known{
        {"00000409", "us"}, {"00010409", "us dvorak"}, {"00020409", "us intl"}, {"00030409", "us dvorak-l"}, {"00040409", "us dvorak-r"}, {"00000809", "gb"},
        {"00001809", "ie"}, {"00000407", "de"}, {"00000807", "ch"}, {"0000100c", "ch fr"}, {"0000040c", "fr"}, {"0000080c", "be"}, {"00000813", "be"},
        {"00000c0c", "ca"}, {"00001009", "ca"}, {"00000410", "it"}, {"0000040a", "es"}, {"0000080a", "latam"}, {"00000816", "pt"}, {"00000416", "br"},
        {"00000413", "nl"}, {"00000414", "no"}, {"0000041d", "se"}, {"00000406", "dk"}, {"0000040b", "fi"}, {"0000040f", "is"}, {"00000415", "pl"},
        {"00000405", "cz"}, {"0000041b", "sk"}, {"0000040e", "hu"}, {"00000418", "ro"}, {"0000041a", "hr"}, {"00000424", "si"}, {"00000402", "bg"},
        {"00000419", "ru"}, {"00000422", "ua"}, {"00000423", "by"}, {"00000408", "gr"}, {"0000041f", "tr"}, {"00000425", "ee"}, {"00000426", "lv"}, {"00000427", "lt"}};
    return known;
}
inline std::string Layout(const std::string &id)
{
    const auto at = Layouts().find(id);
    return at == Layouts().end() ? "" : at->second;
}
// And back: the layout Windows has for one of XKB, `now` when it is that one.
inline std::string WindowsLayout(const std::string &layout, const std::string &variant, const std::string &now)
{
    const std::string full = variant.empty() ? layout : layout + " " + variant;
    if (Layout(now) == full) return now;
    for (const std::string &name : {full, layout})
        for (const auto &[id, known] : Layouts()) if (known == name) return id;
    return HostKeymap::Lower(HostKeymap::WindowsId(HostKeymap::FromXkb(layout)));
}
// A language and country of Windows for LC_TIME and the like.
inline std::string Locale(unsigned id)
{
    static const std::map<unsigned, const char *> known{
        {0x409, "en_US"}, {0x809, "en_GB"}, {0xc09, "en_AU"}, {0x1009, "en_CA"}, {0x1409, "en_NZ"}, {0x1809, "en_IE"}, {0x1c09, "en_ZA"}, {0x407, "de_DE"},
        {0x807, "de_CH"}, {0xc07, "de_AT"}, {0x1007, "de_LU"}, {0x40c, "fr_FR"}, {0x80c, "fr_BE"}, {0xc0c, "fr_CA"}, {0x100c, "fr_CH"}, {0x140c, "fr_LU"},
        {0x410, "it_IT"}, {0x810, "it_CH"}, {0x40a, "es_ES"}, {0xc0a, "es_ES"}, {0x80a, "es_MX"}, {0x2c0a, "es_AR"}, {0x240a, "es_CO"}, {0x340a, "es_CL"},
        {0x280a, "es_PE"}, {0x200a, "es_VE"}, {0x816, "pt_PT"}, {0x416, "pt_BR"}, {0x413, "nl_NL"}, {0x813, "nl_BE"}, {0x414, "nb_NO"}, {0x814, "nn_NO"},
        {0x41d, "sv_SE"}, {0x81d, "sv_FI"}, {0x406, "da_DK"}, {0x40b, "fi_FI"}, {0x40f, "is_IS"}, {0x415, "pl_PL"}, {0x405, "cs_CZ"}, {0x41b, "sk_SK"},
        {0x40e, "hu_HU"}, {0x418, "ro_RO"}, {0x41a, "hr_HR"}, {0x424, "sl_SI"}, {0x402, "bg_BG"}, {0x419, "ru_RU"}, {0x422, "uk_UA"}, {0x423, "be_BY"},
        {0x408, "el_GR"}, {0x41f, "tr_TR"}, {0x425, "et_EE"}, {0x426, "lv_LV"}, {0x427, "lt_LT"}, {0x403, "ca_ES"}, {0x42d, "eu_ES"}, {0x436, "af_ZA"},
        {0x411, "ja_JP"}, {0x412, "ko_KR"}, {0x404, "zh_TW"}, {0x804, "zh_CN"}, {0xc04, "zh_HK"}};
    const auto at = known.find(id);
    return at == known.end() ? "" : at->second;
}
// The refresh rate of the monitor, 0 when nobody can say.
inline int hertz = 0;
class Panel
{
    Display *display = nullptr;
    std::filesystem::path config;
    unsigned ticked = 0;
    std::map<std::string, std::string> last; // what each part saw the last time
    // Whether the text of a part is new; the first time counts when asked.
    bool New(const char *part, const std::string &now, bool first = true)
    {
        const auto at = last.find(part);
        if (at == last.end()) { last[part] = now; return first; }
        if (at->second == now) return false;
        at->second = now;
        return true;
    }
    static bool Command(const std::vector<std::string> &words)
    {
        std::vector<gchar *> list;
        for (const auto &word : words) list.push_back(const_cast<gchar *>(word.c_str()));
        list.push_back(nullptr);
        int status = 1; bool okay = false;
        // A thread of its own, like Desktop::Run of host_desktop_linux.h.
        std::thread([&] { okay = g_spawn_sync(nullptr, list.data(), nullptr, GSpawnFlags(G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL),
                            nullptr, nullptr, nullptr, nullptr, &status, nullptr) && !status; }).join();
        return okay;
    }

    // --- With the password of the user ---------------------------------------
    GPid asking = 0;
    // `script` runs in a terminal, with `root COMMAND` for what needs the
    // rights; its arguments are $1 and so on, never part of the script.
    bool Ask(const std::string &title, const std::string &script, const std::vector<std::string> &arguments)
    {
        if (asking) return false;
        const char *own = getenv("YESTERDESK_TERMINAL");
        gchar *terminal = g_find_program_in_path(own ? own : "xterm");
        if (!terminal) { fprintf(stderr, "NEO98 desktop: no terminal to ask for the password in\n"); return false; }
        const std::string whole = "root() { if [ \"$(id -u)\" = 0 ]; then \"$@\"; elif command -v sudo >/dev/null 2>&1 && id -nG | grep -qwE 'sudo|wheel|admin'; then sudo -- \"$@\";\n"
            "else echo 'The password of root is needed.'; su root -c 'exec \"$0\" \"$@\"' -- \"$@\"; fi; }\n"
            "if ( " + script + "\n); then exit 0; fi\nprintf '\\nNothing was changed. Press Enter. '; read -r _; exit 1";
        std::vector<std::string> words{terminal, "-T", title, "-e", "sh", "-c", whole, "sh"};
        words.insert(words.end(), arguments.begin(), arguments.end());
        g_free(terminal);
        std::vector<gchar *> list;
        for (const auto &word : words) list.push_back(const_cast<gchar *>(word.c_str()));
        list.push_back(nullptr);
        gchar **variables = g_get_environ();
        if (const char *path = getenv("YESTERDESK_PATH")) variables = g_environ_setenv(variables, "PATH", path, TRUE);
        GError *error = nullptr;
        bool started = false;
        std::thread([&] { started = g_spawn_async(nullptr, list.data(), variables, GSpawnFlags(G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD), nullptr, nullptr, &asking, &error); }).join();
        g_strfreev(variables);
        if (!started) { asking = 0; fprintf(stderr, "NEO98 desktop: %s\n", error->message); g_error_free(error); }
        return started;
    }

    // --- Date/Time and the computer's name -----------------------------------
    long long base = 0, moved = 0;
    void Follow()
    {
        unsigned short fields[8];
        LinuxClock::Now(fields);
        X86::Application::FollowHostClock(fields);
        moved = 0;
    }
    void Clock()
    {
        unsigned short fields[8];
        struct timespec steady{}; clock_gettime(CLOCK_MONOTONIC, &steady);
        const long long ahead = LinuxClock::Now(fields) - (steady.tv_sec * 1000LL + steady.tv_nsec / 1000000);
        const auto far = [](long long a, long long b) { return std::llabs(a - b) > 2000; };
        const std::string zone = Text(Machine, LinuxClock::ZoneKey, "StandardName");
        // The clock of Linux was set, or the computer slept.
        if (!base || far(ahead, base)) { base = ahead; Follow(); }
        if (asking) return;
        const long long offset = X86::Application::GuestClockOffset();
        // Windows moves its clock at a change of daylight time, as Linux did.
        const bool summer = New("daylight", Text(Machine, LinuxClock::ZoneKey, "ActiveTimeBias"), false);
        if (summer && zone == last["zone"] && std::llabs(std::llabs(offset) - 3600000) < 2000) { Follow(); return; }
        if (!last.count("zone")) last["zone"] = zone;
        if (zone != last["zone"])
        {
            // The page sets the clock with the zone; Linux keeps the right time.
            const std::string city = LinuxClock::City(zone);
            last["zone"] = zone;
            if (!city.empty() && city != LinuxClock::LocalCity())
                Ask("Time zone", "echo \"Windows changes the time zone of this computer to $1.\"; root timedatectl set-timezone \"$1\"", {city});
            Follow();
            return;
        }
        if (std::llabs(offset) <= 2000) { moved = 0; return; }
        // The same twice: the page is done.
        if (!moved || far(offset, moved)) { moved = offset; return; }
        Ask("Date and time", "echo 'Windows sets the clock of this computer. It is no longer set over the network.'\n"
            "root sh -c 'timedatectl set-ntp false; timedatectl set-time \"$(date -d \"$1 seconds\" \"+%F %T\")\"' sh \"$1\"", {(offset < 0 ? "" : "+") + std::to_string(offset / 1000)});
        moved = 0;
        if (!asking) Follow();
    }
    // Done or refused: Windows has what Linux has.
    void Settled()
    {
        tzset();
        LinuxClock::Store(Registry::System(), time(nullptr));
        last["zone"] = Text(Machine, LinuxClock::ZoneKey, "StandardName");
        last["daylight"] = Text(Machine, LinuxClock::ZoneKey, "ActiveTimeBias");
        Follow();
        char host[256] = {}; gethostname(host, sizeof host - 1);
        HostRegistry::NameComputer(Registry::System(), host);
        last["name"] = Text(Machine, ComputerKey, "ComputerName");
    }
    static constexpr const char *ComputerKey = "System\\CurrentControlSet\\Control\\ComputerName\\ComputerName";
    void Name()
    {
        const std::string name = Text(Machine, ComputerKey, "ComputerName");
        if (asking || !New("name", name, false) || name.empty() || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos ||
            name.front() == '-' || name.back() == '-') return;
        char now[256] = {}; gethostname(now, sizeof now - 1);
        std::string lower = name; for (char &c : lower) c = g_ascii_tolower(c);
        if (g_ascii_strcasecmp(now, lower.c_str()))
            Ask("Computer name", "echo \"Windows changes the name of this computer to $1.\"; root hostnamectl set-hostname \"$1\"", {lower});
    }

    // --- Mouse and keyboard --------------------------------------------------
    bool swapped = false;
    void Mouse()
    {
        const bool swap = User::SystemSettings().metrics[23];
        if (swap != swapped)
        {
            unsigned char map[256] = {};
            const int count = XGetPointerMapping(display, map, sizeof map);
            if (count >= 3) { map[0] = swap ? 3 : 1; map[2] = swap ? 1 : 3; }
            if (count >= 3 && XSetPointerMapping(display, map, count) == MappingSuccess) swapped = swap; // busy while a button is held
        }
        // Never set in Windows, it is that of Linux.
        const int speed = Number(User, "Control Panel\\Mouse", "MouseSensitivity", 0);
        if (New("speed", std::to_string(speed)) && speed)
        {
            // 1 to 20, and 10 changes nothing; libinput has -1 to 1.
            // shortcut: a mouse plugged in later has its own speed; when that
            // is noticed, listen for XI_HierarchyChanged.
            const float amount = std::max(-1.f, std::min(1.f, (speed - 10) / 10.f));
            const Atom property = XInternAtom(display, "libinput Accel Speed", False), real = XInternAtom(display, "FLOAT", False);
            int count = 0; bool found = false;
            XIDeviceInfo *devices = XIQueryDevice(display, XIAllDevices, &count);
            for (int i = 0; devices && i < count; ++i)
            {
                Atom type = 0; int format = 0; unsigned long items = 0, left = 0; unsigned char *data = nullptr;
                if (devices[i].use != XISlavePointer || XIGetProperty(display, devices[i].deviceid, property, 0, 1, False, real, &type, &format, &items, &left, &data) != Success) continue;
                if (type == real && items == 1) { XIChangeProperty(display, devices[i].deviceid, property, real, 32, XIPropModeReplace, reinterpret_cast<unsigned char *>(const_cast<float *>(&amount)), 1); found = true; }
                if (data) XFree(data);
            }
            if (devices) XIFreeDeviceInfo(devices);
            if (!found) XChangePointerControl(display, True, True, int(std::lround(16 * std::pow(2., amount * 2))), 16, 0);
        }
    }
    // The layout of Linux is that of Windows, whoever changed it: at the start,
    // after setxkbmap and after a key that switches between two.
    std::string Preload()
    {
        std::string id = Text(User, "Keyboard Layout\\Preload", "");
        if (id.empty()) id = Text(User, "Keyboard Layout\\Preload\\1", "");
        if (const std::string other = Text(User, "Keyboard Layout\\Substitutes", id.c_str()); !other.empty()) id = other;
        return HostKeymap::Lower(id);
    }
    void FromLinux()
    {
        if (getenv("NEO98_KEYMAP")) return; // somebody wants another
        // The names of XKB: rules, model, layouts, variants, options.
        Atom type = 0; int format = 0; unsigned long length = 0, more = 0; unsigned char *data = nullptr;
        std::vector<std::string> names;
        if (XGetWindowProperty(display, DefaultRootWindow(display), XInternAtom(display, "_XKB_RULES_NAMES", False), 0, 256, False, XA_STRING,
                               &type, &format, &length, &more, &data) == Success && data && format == 8)
            for (unsigned long at = 0; at < length; at += names.back().size() + 1) names.emplace_back(reinterpret_cast<char *>(data) + at);
        if (data) XFree(data);
        XkbStateRec state{};
        XkbDescPtr keys = XkbGetMap(display, XkbAllClientInfoMask, XkbUseCoreKbd);
        if (names.size() < 4 || !keys || XkbGetState(display, XkbUseCoreKbd, &state) != Success) { if (keys) XkbFreeKeyboard(keys, 0, True); return; }
        const auto part = [&](std::string list) { for (int i = 0; i < state.group; ++i) { const size_t comma = list.find(','); list = comma == std::string::npos ? "" : list.substr(comma + 1); } return list.substr(0, list.find(',')); };
        const std::string layout = part(names[2]), variant = part(names[3]), now = Preload();
        const std::string id = WindowsLayout(layout, variant, now);
        const unsigned language = unsigned(strtoul(id.c_str(), nullptr, 16)) & 65535;
        const auto symbol = [&](unsigned scan, unsigned level) -> unsigned long {
            const int key = int(scan) + 8, groups = key <= keys->max_key_code ? XkbKeyNumGroups(keys, key) : 0; // evdev numbers them so
            if (!groups) return 0;
            const int group = state.group % groups;
            return int(level) < XkbKeyGroupWidth(keys, key, group) ? XkbKeySymEntry(keys, key, int(level), group) : 0;
        };
        // The five tables of Neo98 are those of Windows itself.
        const char *own = variant.empty() && layout != "at" ? HostKeymap::FromXkb(layout) : nullptr;
        unsigned known = language;
        if (own) LinuxLayout::Clear(known);
        else if (!LinuxLayout::Make(language, symbol)) LinuxLayout::Clear(known = 0x409);
        XkbFreeKeyboard(keys, 0, True);
        HostKeymap::Live() = known; X86::Application::host_keyboard_layouts = true;
        X86::Application::SetHostKeyboardLayout(known);
        printf("NEO98 HOST keyboard layout %s%s%s is %s of Windows\n", layout.c_str(), variant.empty() ? "" : " ", variant.c_str(), id.c_str()); fflush(stdout);
        if (id != now)
        {
            auto &store = Registry::System();
            unsigned key = 0; bool created = false;
            // A layout that is not the first of its language is the substitute of it.
            const std::string first = "0000" + id.substr(4);
            if (!store.Open(store.roots[User], "Keyboard Layout\\Preload\\1", true, key, created)) store.Set(key, "", 1, first.c_str(), unsigned(first.size()) + 1);
            if (!store.Open(store.roots[User], "Keyboard Layout\\Substitutes", true, key, created))
            {
                if (first == id) store.DeleteValue(key, first.c_str());
                else store.Set(key, first.c_str(), 1, id.c_str(), unsigned(id.size()) + 1);
            }
        }
        // Kept for the next login, unless it is only the one of the system.
        const std::string chosen = names[2] + " " + names[3];
        if (New("chosen", chosen, false)) g_file_set_contents((config / "keyboard").c_str(), (chosen + "\n").c_str(), -1, nullptr);
        New("layout", Preload()); // no news from Windows
    }
    // Accessibility Options, for Linux windows: Windows does it for its own, and
    // the X server for all, so it is on only while one of Linux has the keyboard.
    unsigned access = 0;
    void Access(bool linux_window)
    {
        static const std::string key = "Control Panel\\Accessibility\\";
        const bool sticky = Number(User, key + "StickyKeys", "On", 0), filter = Number(User, key + "KeyboardResponse", "On", 0), mouse = Number(User, key + "MouseKeys", "On", 0);
        const int slow = Number(User, key + "KeyboardResponse", "DelayBeforeAcceptancce", 1000), bounce = Number(User, key + "KeyboardResponse", "BounceTime", 0);
        const unsigned want = !linux_window ? 0 : (sticky ? XkbStickyKeysMask : 0) | (filter && bounce ? XkbBounceKeysMask : 0) | (filter && !bounce && slow ? XkbSlowKeysMask : 0) |
                                                      (mouse ? XkbMouseKeysMask | XkbMouseKeysAccelMask : 0);
        if (want == access) return;
        XkbDescPtr keys = XkbGetMap(display, 0, XkbUseCoreKbd);
        if (!keys) return;
        if (XkbGetControls(display, XkbAllControlsMask, keys) == Success)
        {
            const unsigned ours = XkbStickyKeysMask | XkbBounceKeysMask | XkbSlowKeysMask | XkbMouseKeysMask | XkbMouseKeysAccelMask;
            keys->ctrls->enabled_ctrls = (keys->ctrls->enabled_ctrls & ~ours) | want;
            keys->ctrls->slow_keys_delay = static_cast<unsigned short>(std::max(1, slow));
            keys->ctrls->debounce_delay = static_cast<unsigned short>(std::max(1, bounce));
            keys->ctrls->ax_options |= XkbAX_LatchToLockMask;
            XkbSetControls(display, XkbControlsEnabledMask | XkbSlowKeysMask | XkbBounceKeysMask | XkbStickyKeysMask, keys);
            // A modifier it holds does not stay for Windows.
            if (access & XkbStickyKeysMask) { XkbLatchModifiers(display, XkbUseCoreKbd, 0xff, 0); XkbLockModifiers(display, XkbUseCoreKbd, ShiftMask | ControlMask | Mod1Mask, 0); }
        }
        XkbFreeKeyboard(keys, 0, True);
        access = want;
    }

    // --- Display and Power Management ----------------------------------------
    static constexpr const char *Adapter = "System\\CurrentControlSet\\Services\\Class\\Display\\0000";
    std::string output;
    bool Set(const std::string &size, int rate)
    {
        std::vector<std::string> words{"xrandr", "--output", output, "--mode", size};
        if (rate > 0) { words.push_back("--rate"); words.push_back(std::to_string(rate)); }
        if (!Command(words)) return false;
        g_file_set_contents((config / "monitor").c_str(), (output + " " + size + (rate > 0 ? " " + std::to_string(rate) : "") + "\n").c_str(), -1, nullptr);
        return true;
    }
    static void Write(const std::string &path, const char *name, const std::string &text)
    {
        auto &store = Registry::System(); unsigned key = 0; bool created = false;
        if (Text(Machine, path, name) != text && !store.Open(store.roots[Machine], path.c_str(), true, key, created))
            store.Set(key, name, 1, text.c_str(), unsigned(text.size()) + 1);
    }
    // Display > Advanced > Adapter has a list of refresh rates when the driver
    // names them: MODES\<bits>\<size>. A number it chose is with the mode; without
    // one DEFAULT has -1 for "Optimal" and 0 for the choice of the adapter.
    void Rates(int width, int height)
    {
        const std::string chosen = std::string(Adapter) + "\\DEFAULT", size = std::to_string(width) + "x" + std::to_string(height);
        // The depth of the settings can be that of a trial of the page, so all are read.
        int rate = hertz;
        const auto choice = [&] {
            const std::string standard = Text(Machine, chosen, "RefreshRate");
            std::string all;
            for (const char *bits : {"8", "16", "24", "32"})
            {
                const std::string mode = std::string(Adapter) + "\\MODES\\" + bits + "\\" + std::to_string(width) + "," + std::to_string(height), text = Text(Machine, mode, "RefreshRate");
                if (!Text(Machine, mode, "").empty() && text != std::to_string(hertz)) rate = atoi((text.empty() ? standard : text).c_str());
                all += text + "/";
            }
            return all + standard;
        };
        if (New("rate", choice(), false))
        {
            if (rate < 0) for (const int one : rates[{width, height}]) rate = std::max(rate, one); // Optimal
            if (rate != hertz && !output.empty()) Set(size, rate);
            relook = true;
        }
        if (!std::exchange(relook, false)) return;
        rates.clear(); output.clear(); hertz = 0;
        std::pair<int, int> shown;
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        if (!all) return;
        const RROutput primary = XRRGetOutputPrimary(display, DefaultRootWindow(display));
        for (int i = 0; i < all->noutput; ++i)
        {
            XRROutputInfo *info = XRRGetOutputInfo(display, all, all->outputs[i]);
            XRRCrtcInfo *now = info && info->crtc && (output.empty() || all->outputs[i] == primary) ? XRRGetCrtcInfo(display, all, info->crtc) : nullptr;
            if (now)
            {
                output = info->name; rates.clear(); hertz = 0;
                for (int k = 0; k < all->nmode; ++k)
                {
                    const XRRModeInfo &mode = all->modes[k];
                    if (!mode.hTotal || !mode.vTotal || std::find(info->modes, info->modes + info->nmode, mode.id) == info->modes + info->nmode) continue;
                    const double lines = mode.vTotal * (mode.modeFlags & RR_DoubleScan ? 2.0 : 1.0) / (mode.modeFlags & RR_Interlace ? 2.0 : 1.0);
                    const int rate = int(double(mode.dotClock) / mode.hTotal / lines + 0.5);
                    if (!(mode.modeFlags & RR_Interlace)) rates[{int(mode.width), int(mode.height)}].insert(rate);
                    if (mode.id == now->mode) { hertz = rate; shown = {int(mode.width), int(mode.height)}; }
                }
                XRRFreeCrtcInfo(now);
            }
            if (info) XRRFreeOutputInfo(info);
        }
        XRRFreeScreenResources(all);
        if (!hertz) return;
        for (const auto &[at, list] : rates)
            for (const int bits : {8, 16, 24, 32})
            {
                const std::string mode = std::string(Adapter) + "\\MODES\\" + std::to_string(bits) + "\\" + std::to_string(at.first) + "," + std::to_string(at.second);
                unsigned key = 0; bool created = false; auto &store = Registry::System();
                if (store.Open(store.roots[Machine], mode.c_str(), false, key, created)) continue; // not a mode of Windows
                std::string text;
                for (const int rate : list) text += (text.empty() ? "" : ",") + std::to_string(rate);
                Write(mode, "", text);
                if (at == shown) Write(mode, "RefreshRate", std::to_string(hertz)); // it reads this one first
            }
        // It asks for the size of the monitor first, in ten bytes: 16384,16384 of the
        // class key does not fit, and without a size there is no list.
        Write(Neo98Hardware::MonitorNode, "MaxResolution", "9999,9999");
        Write(chosen, "RefreshRate", std::to_string(hertz));
        last["rate"] = choice();
    }
    std::map<std::pair<int, int>, std::set<int>> rates;
    std::string wish;
    void Monitor(int width, int height)
    {
        const std::string mode = Text(Config, "Display\\Settings", "Resolution");
        int w = 0, h = 0;
        // The Advanced pages try 640x480 and put the size of the host back, which
        // leaves the text of the trial there: Windows wants what HostDisplay says.
        X86::Application::HostDisplay(w, h);
        if (w) { last["mode"].clear(); wish.clear(); return; }
        if (std::exchange(wish, mode) != mode) return; // it is in the middle of that
        if (!New("mode", mode, false) || sscanf(mode.c_str(), "%d , %d", &w, &h) != 2 || (w == width && h == height)) return;
        const std::string size = std::to_string(w) + "x" + std::to_string(h);
        if (!output.empty() && Set(size, hertz))
            relook = true;
        else
        {
            fprintf(stderr, "NEO98 desktop: the monitor has no mode %s\n", size.c_str());
            X86::Application::SetHostDisplay(width, height, true);
        }
    }
    std::map<unsigned, std::string> inhibited; // by a film or a call: who asked
    unsigned cookies = 0, dark = 0;
    void Idle(X86::Application &app)
    {
        static XScreenSaverInfo *info = XScreenSaverAllocInfo();
        // Keys and movements in Linux windows are news to Windows.
        if (!inhibited.empty() || (info && XScreenSaverQueryInfo(display, DefaultRootWindow(display), info) && info->idle < 1000)) app.NoteHardwareInput();
        const unsigned level = User::DisplayPower();
        int events = 0, errors = 0;
        if (level == dark || !DPMSQueryExtension(display, &events, &errors) || !DPMSCapable(display)) return;
        dark = level;
        DPMSEnable(display);
        DPMSForceLevel(display, level > 1 ? DPMSModeOff : level ? DPMSModeStandby : DPMSModeOn);
    }
    // Films keep the screen saver away through this.
    static void Serve(GDBusConnection *bus, const char *, gpointer data)
    {
        static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='org.freedesktop.ScreenSaver'>"
            "<method name='Inhibit'><arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='u' direction='out'/></method>"
            "<method name='UnInhibit'><arg type='u' direction='in'/></method></interface></node>", nullptr);
        static const GDBusInterfaceVTable table = {[](GDBusConnection *connection, const char *sender, const char *, const char *, const char *method, GVariant *arguments,
                                                      GDBusMethodInvocation *invocation, gpointer to) {
            auto *panel = static_cast<Panel *>(to);
            if (!strcmp(method, "UnInhibit"))
            {
                unsigned cookie = 0; g_variant_get(arguments, "(u)", &cookie); panel->inhibited.erase(cookie);
                g_dbus_method_invocation_return_value(invocation, nullptr);
                return;
            }
            panel->inhibited[++panel->cookies] = sender;
            g_bus_watch_name_on_connection(connection, sender, G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr, [](GDBusConnection *, const char *gone, gpointer from) {
                auto &all = static_cast<Panel *>(from)->inhibited;
                for (auto at = all.begin(); at != all.end();) at = at->second == gone ? all.erase(at) : std::next(at);
            }, panel, nullptr);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(u)", panel->cookies));
        }, nullptr, nullptr, {}};
        for (const char *path : {"/org/freedesktop/ScreenSaver", "/ScreenSaver"}) g_dbus_connection_register_object(bus, path, node->interfaces[0], &table, data, nullptr, nullptr);
    }

    // --- Internet Options, Sounds --------------------------------------------
    static Proxy Server()
    {
        static const char key[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";
        auto &store = Registry::System();
        unsigned node = 0; bool created = false; const Registry::Value *value = nullptr;
        const bool on = !store.Open(store.roots[User], key, false, node, created) && !store.Query(node, "ProxyEnable", value) && value->size && value->data &&
                        value->data[0] && value->data[0] != '0'; // four bytes, or a text
        return Proxy::Parse(on, Text(User, key, "ProxyServer"), Text(User, key, "ProxyOverride"), Text(User, key, "AutoConfigURL"));
    }
    void Internet()
    {
        const Proxy proxy = Server();
        std::string all = proxy.script + "|" + proxy.without;
        for (const auto &[protocol, server] : proxy.servers) all += "|" + protocol + "=" + server;
        const bool none = proxy.servers.empty() && proxy.script.empty();
        // None at the start: what Linux has stays.
        if (!New("proxy", all, !none)) return;
        GSettingsSchemaSource *source = g_settings_schema_source_get_default();
        GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, "org.gnome.system.proxy", TRUE) : nullptr;
        if (!schema) return;
        g_settings_schema_unref(schema);
        GSettings *settings = g_settings_new("org.gnome.system.proxy");
        g_settings_set_string(settings, "mode", none ? "none" : proxy.servers.empty() ? "auto" : "manual");
        g_settings_set_string(settings, "autoconfig-url", proxy.script.c_str());
        gchar **hosts = g_strsplit(proxy.without.c_str(), ",", -1);
        g_settings_set_strv(settings, "ignore-hosts", hosts);
        g_strfreev(hosts);
        for (const char *protocol : {"http", "https", "socks"})
        {
            const auto at = proxy.servers.find(protocol);
            const std::string server = at == proxy.servers.end() ? "" : at->second;
            const size_t colon = server.rfind(':');
            GSettings *child = g_settings_get_child(settings, protocol);
            g_settings_set_string(child, "host", server.substr(0, colon).c_str());
            g_settings_set_int(child, "port", colon == std::string::npos ? server.empty() ? 0 : 80 : std::max(0, std::min(65535, atoi(server.c_str() + colon + 1))));
            g_object_unref(child);
        }
        g_object_unref(settings);
        g_settings_sync();
    }
    // The sounds of Windows as a sound theme. An event without one is silent, as
    // in Windows, not the one of another theme.
    bool noise = false;
    bool Sounds()
    {
        static const struct { const char *app, *event, *names; } events[] = {
            {".Default", ".Default", "bell"}, {".Default", "SystemAsterisk", "dialog-information complete message"},
            {".Default", "SystemExclamation", "dialog-warning window-attention"}, {".Default", "SystemHand", "dialog-error suspend-error"},
            {".Default", "SystemQuestion", "dialog-question window-question"}, {".Default", "MailBeep", "message-new-email message-new-instant"},
            {"Explorer", "EmptyRecycleBin", "trash-empty"}, {".Default", "MenuPopup", "menu-popup"}, {".Default", "MenuCommand", "menu-click"},
            // Windows itself plays these for the frames of Linux windows.
            {nullptr, nullptr, "window-new window-close window-minimized window-maximized window-unminimized window-unmaximized"}};
        std::string all;
        std::vector<std::string> files;
        for (const auto &event : events)
        {
            std::string file = event.app ? Text(User, std::string("AppEvents\\Schemes\\Apps\\") + event.app + "\\" + event.event + "\\.Current", "") : "";
            if (!file.empty() && file.find('\\') == std::string::npos) file = "C:\\WINDOWS\\MEDIA\\" + file;
            files.push_back(file); all += file + "|";
        }
        if (!New("sounds", all)) return false;
        namespace fs = std::filesystem;
        std::error_code error;
        const fs::path theme = fs::path(g_get_user_data_dir()) / "sounds/YesterDesk";
        fs::remove_all(theme, error); fs::create_directories(theme / "stereo", error);
        noise = false;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const std::string path = files[i].empty() ? "" : LinuxTypes::HostPath(files[i]);
            std::istringstream names(events[i].names);
            for (std::string name; names >> name;)
                if (path.empty()) g_file_set_contents((theme / "stereo" / (name + ".disabled")).c_str(), "", 0, nullptr);
                else { fs::create_symlink(fs::absolute(path, error), theme / "stereo" / (name + ".wav"), error); noise = true; }
        }
        g_file_set_contents((theme / "index.theme").c_str(), "[Sound Theme]\nName=YesterDesk\nDirectories=stereo\n\n[stereo]\nOutputProfile=stereo\n", -1, nullptr);
        return true;
    }
    // GTK 3 plays them with a module, and complains in every program when told
    // of one that is not installed.
    static bool Module()
    {
        glob_t found{};
        const bool there = !glob("/usr/lib*/gtk-3.0/modules/libcanberra-gtk-module.so", 0, nullptr, &found) ||
                           !glob("/usr/lib/*/gtk-3.0/modules/libcanberra-gtk-module.so", 0, nullptr, &found);
        globfree(&found);
        return there;
    }

public:
    // For the settings of GTK, and as lines of kdeglobals.
    std::map<std::string, int> numbers;
    std::map<std::string, std::string> strings;
    std::string kde;
    bool relook = true; // the monitor is in another mode
    bool borrowed = false; // for a while only
    bool relayout = true; // the keyboard of Linux has another layout
    int screens = 0; // the first event of XRandR
    void Start(Display *to)
    {
        display = to;
        const char *folder = getenv("YESTERDESK_CONFIG");
        config = folder ? folder : g_get_user_config_dir();
        // Windows darkens the screen, not the X server; and SDL, which keeps it lit
        // as if someone touched a key twice a minute, must not.
        SDL_EnableScreenSaver();
        XSetScreenSaver(display, 0, 0, DefaultBlanking, DefaultExposures);
        int events = 0, errors = 0;
        if (XRRQueryExtension(display, &screens, &errors)) XRRSelectInput(display, DefaultRootWindow(display), RRScreenChangeNotifyMask | RRCrtcChangeNotifyMask);
        else screens = 0;
        if (DPMSQueryExtension(display, &events, &errors)) DPMSSetTimeouts(display, 0, 0, 0);
        g_bus_own_name(G_BUS_TYPE_SESSION, "org.freedesktop.ScreenSaver", G_BUS_NAME_OWNER_FLAGS_NONE, Serve, nullptr, nullptr, this, nullptr);
    }
    void Keyboard()
    {
        if (relayout) { relayout = false; FromLinux(); }
        const auto &settings = User::SystemSettings();
        // 2 to 30 characters a second after a quarter to a whole second.
        if (settings.typematic && New("repeat", std::to_string(settings.keyboard)))
            XkbSetAutoRepeatRate(display, XkbUseCoreKbd, ((settings.keyboard >> 5 & 3) + 1) * 250, unsigned(1000 / (2 + 28 * (settings.keyboard & 31) / 31.)));
        const std::string id = Preload();
        if (const std::string layout = Layout(id); New("layout", id, false) && !layout.empty())
        {
            const size_t space = layout.find(' ');
            Command({"setxkbmap", "-layout", layout.substr(0, space), "-variant", space == std::string::npos ? "" : layout.substr(space + 1)});
        }
    }
    // True when the numbers for the toolkits are new.
    bool Pump(X86::Application &app, int width, int height, bool linux_window)
    {
        if (asking && waitpid(asking, nullptr, WNOHANG)) { asking = 0; Settled(); }
        Access(linux_window);
        if (ticked && g_get_monotonic_time() / 1000 - ticked < 500) return false;
        ticked = std::max(1u, unsigned(g_get_monotonic_time() / 1000));
        Idle(app); Clock(); Name(); Mouse(); Keyboard(); if (!borrowed) { Monitor(width, height); Rates(width, height); } Internet();
        bool changed = Sounds();
        const int blink = Number(User, "Control Panel\\Desktop", "CursorBlinkRate", 500);
        numbers = {{"Net/DoubleClickTime", int(User::GetDoubleClickTime())}, {"Net/CursorBlink", blink > 0}, {"Net/CursorBlinkTime", 2 * std::max(100, blink)},
                   {"Net/DndDragThreshold", 4}, {"Net/EnableEventSounds", noise}};
        strings = {{"Net/SoundThemeName", "YesterDesk"}};
        static const bool module = Module();
        static const std::string own = [] { const char *path = getenv("YESTERDESK_GTK_MODULE"); return std::string(path && !::access(path, R_OK) ? path : ""); }();
        if (module || !own.empty()) strings["Gtk/Modules"] = (module ? "canberra-gtk-module" : "") + std::string(module && !own.empty() ? ":" : "") + own;
        kde = "DoubleClickInterval=" + std::to_string(User::GetDoubleClickTime()) + "\nCursorBlinkRate=" + std::to_string(blink > 0 ? 2 * blink : 0) +
              "\nWheelScrollLines=" + std::to_string(std::max(1, std::min(20, int(User::SystemSettings().wheel_lines)))) + "\n";
        return New("toolkits", kde) || changed;
    }
    bool Swapped() const { return swapped; }
    // What a program gets that starts now.
    static void Launch(GAppLaunchContext *context)
    {
        const Proxy proxy = Server();
        for (const auto &[protocol, server] : proxy.servers)
        {
            const std::string name = protocol == "socks" ? "all_proxy" : protocol + "_proxy";
            g_app_launch_context_setenv(context, name.c_str(), ((protocol == "socks" ? "socks5://" : "http://") + server).c_str());
        }
        if (!proxy.servers.empty()) g_app_launch_context_setenv(context, "no_proxy", proxy.without.c_str());
        // Regional Settings, once they are not those Windows was installed with.
        const std::string chosen = Text(User, "Control Panel\\International", "Locale"), installed = Text(Machine, "System\\CurrentControlSet\\Control\\Nls\\Locale", "");
        const unsigned id = unsigned(strtoul(chosen.c_str(), nullptr, 16));
        const std::string name = Locale(id) + ".UTF-8";
        if (chosen.empty() || id == strtoul(installed.c_str(), nullptr, 16) || name.size() < 10) return;
        if (const locale_t made = newlocale(LC_ALL_MASK, name.c_str(), nullptr))
        {
            freelocale(made);
            for (const char *kind : {"LC_NUMERIC", "LC_TIME", "LC_MONETARY", "LC_MEASUREMENT", "LC_PAPER"}) g_app_launch_context_setenv(context, kind, name.c_str());
        }
        else fprintf(stderr, "NEO98 desktop: Linux has no locale %s\n", name.c_str());
    }
    // Add/Remove Programs: `entry` is the .desktop file of the program.
    void Uninstall(const std::string &entry, const std::string &title)
    {
        Ask("Remove " + title, "file=$1; name=$2\n"
            "case $file in\n*/flatpak/*) flatpak uninstall \"$(basename \"$file\" .desktop)\"; exit ;;\n*/snapd/*) package=$(basename \"$file\"); package=${package%%_*}; set -- snap remove ;;\n"
            "*) if command -v dpkg-query >/dev/null && package=$(dpkg-query -S \"$file\" 2>/dev/null); then package=${package%%:*}; set -- apt-get remove\n"
            "elif command -v rpm >/dev/null && package=$(rpm -qf --qf '%{NAME}\\n' \"$file\" 2>/dev/null); then set -- dnf remove\n"
            "elif command -v pacman >/dev/null && package=$(pacman -Qqo \"$file\" 2>/dev/null); then set -- pacman -R\n"
            "else echo \"$name belongs to no package. Its entry is $file.\"; exit 1; fi ;;\nesac\n"
            "printf 'Remove %s (package %s) from this computer? [y/N] ' \"$name\" \"$package\"; read -r answer; case $answer in [Yy]*) root \"$@\" \"$package\" ;; *) exit 1 ;; esac", {entry, title});
    }
};
}

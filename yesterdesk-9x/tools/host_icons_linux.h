// SPDX-License-Identifier: GPL-2.0-or-later
// The icons of Windows as the icon theme "Yesterdesk-Icons" for Linux programs
// (docs/DESKTOP-SESSION.md), written from the user's own Windows, and the
// logos of Linux programs drawn the way of Windows 9x.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
namespace LinuxIcons
{
namespace fs = std::filesystem;
using Pixbuf = std::shared_ptr<GdkPixbuf>;
constexpr const char *Theme = "Yesterdesk-Icons";

struct Picture
{
    int w = 0, h = 0; std::vector<unsigned> argb;
    unsigned At(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? 0 : argb[size_t(y) * size_t(w) + size_t(x)]; }
    unsigned &To(int x, int y) { return argb[size_t(y) * size_t(w) + size_t(x)]; }
    static Picture Blank(int w, int h) { return {w, h, std::vector<unsigned>(size_t(w) * size_t(h), 0)}; }
    static Picture From(const GdkPixbuf *from)
    {
        Picture out = Blank(gdk_pixbuf_get_width(from), gdk_pixbuf_get_height(from));
        const int n = gdk_pixbuf_get_n_channels(from), stride = gdk_pixbuf_get_rowstride(from);
        const guchar *data = gdk_pixbuf_read_pixels(from);
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
            {
                const guchar *p = data + y * stride + x * n;
                out.To(x, y) = unsigned(n == 4 ? p[3] : 255) << 24 | unsigned(p[0]) << 16 | unsigned(p[1]) << 8 | p[2];
            }
        return out;
    }
    Pixbuf Made() const
    {
        GdkPixbuf *to = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                guchar *p = gdk_pixbuf_get_pixels(to) + y * gdk_pixbuf_get_rowstride(to) + x * 4;
                const unsigned c = At(x, y);
                p[0] = guchar(c >> 16); p[1] = guchar(c >> 8); p[2] = guchar(c); p[3] = guchar(c >> 24);
            }
        return Pixbuf(to, [](GdkPixbuf *q) { g_object_unref(q); });
    }
    // In the middle of a larger square: never scaled, as Windows does not.
    Picture Padded(int size) const
    {
        Picture out = Blank(size, size);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            if (const int tx = x + (size - w) / 2, ty = y + (size - h) / 2; tx >= 0 && ty >= 0 && tx < size && ty < size) out.To(tx, ty) = At(x, y);
        return out;
    }
};

// The icons and bitmaps in a program file of Windows, of 32 (PE) or 16 bits (NE).
class Program
{
    std::string data;
    std::map<unsigned, std::vector<std::pair<unsigned, std::pair<size_t, size_t>>>> found; // type: id, place, length
    unsigned Word(size_t at) const { return at + 2 <= data.size() ? (unsigned char)data[at] | unsigned((unsigned char)data[at + 1]) << 8 : 0u; }
    unsigned Long(size_t at) const { return Word(at) | Word(at + 2) << 16; }
    void Add(unsigned type, unsigned id, size_t at, size_t length)
    {
        if (at && at < data.size() && length <= data.size() - at) found[type].push_back({id, {at, length}});
    }
    void Wide(size_t pe)
    {
        const auto place = [&](unsigned rva) -> size_t {
            for (unsigned i = 0; i < Word(pe + 6); ++i)
            {
                const size_t at = pe + 24 + Word(pe + 20) + i * 40;
                if (rva >= Long(at + 12) && rva - Long(at + 12) < std::max(Long(at + 8), Long(at + 16))) return size_t(Long(at + 20)) + rva - Long(at + 12);
            }
            return 0;
        };
        const unsigned start = Long(pe + 24 + 96 + 16);
        const size_t root = start ? place(start) : 0;
        if (!root) return;
        const auto each = [&](size_t folder, const auto &use) {
            for (unsigned i = 0, n = std::min(Word(folder + 12) + Word(folder + 14), 4096u); i < n; ++i) use(Long(folder + 16 + i * 8), Long(folder + 20 + i * 8)); };
        each(root, [&](unsigned type, unsigned names) {
            if (type != 1 && type != 2 && type != 3 && type != 12 && type != 14) return;
            each(root + (names & 0x7fffffff), [&](unsigned id, unsigned languages) {
                const size_t entry = root + Long(root + (languages & 0x7fffffff) + 20);
                Add(type, id, place(Long(entry)), Long(entry + 4));
            });
        });
    }
    void Narrow(size_t ne)
    {
        size_t at = ne + Word(ne + 0x24);
        const unsigned shift = Word(at) & 15;
        at += 2;
        while (const unsigned type = Word(at))
        {
            const unsigned count = Word(at + 2);
            at += 8;
            for (unsigned i = 0; i < count; ++i, at += 12)
                Add(type & 0x7fff, Word(at + 6) & 0x7fff, size_t(Word(at)) << shift, size_t(Word(at + 2)) << shift);
        }
    }
    // A DIB; an icon has twice the height and a mask of one bit below.
    bool Read(size_t at, size_t length, bool icon, Picture &out) const
    {
        const int w = int(Long(at + 4)), h = int(Long(at + 8)) / (icon ? 2 : 1);
        const unsigned bits = Word(at + 14), colours = bits > 8 ? 0 : Long(at + 32) ? std::min(Long(at + 32), 1u << bits) : 1u << bits;
        if (Long(at) != 40 || Long(at + 16) || w <= 0 || h <= 0 || w > 2048 || h > 256 || (bits != 1 && bits != 4 && bits != 8 && bits != 24)) return false;
        const size_t rows = at + 40 + colours * 4, stride = (size_t(w) * bits + 31) / 32 * 4, mask = rows + stride * size_t(h), narrow = (size_t(w) + 31) / 32 * 4;
        if (mask + (icon ? narrow * size_t(h) : 0) > at + length) return false;
        out = Picture::Blank(w, h);
        const auto byte = [&](size_t i) { return unsigned((unsigned char)data[i]); };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const size_t row = rows + stride * size_t(h - 1 - y);
                unsigned colour = 0;
                if (bits == 24) colour = byte(row + size_t(x) * 3) | byte(row + size_t(x) * 3 + 1) << 8 | byte(row + size_t(x) * 3 + 2) << 16;
                else
                {
                    const unsigned index = byte(row + size_t(x) * bits / 8) >> (8 - bits - unsigned(x) * bits % 8) & ((1u << bits) - 1);
                    if (index < colours) colour = Long(at + 40 + index * 4) & 0xffffff;
                }
                if (!icon || !(byte(mask + narrow * size_t(h - 1 - y) + size_t(x) / 8) >> (7 - x % 8) & 1)) out.To(x, y) = colour | 0xff000000u;
            }
        return true;
    }
    const std::pair<size_t, size_t> *Find(unsigned type, unsigned id) const
    {
        const auto all = found.find(type);
        if (all != found.end()) for (const auto &one : all->second) if (one.first == id) return &one.second;
        return nullptr;
    }
public:
    explicit Program(const fs::path &file)
    {
        std::ifstream in(file, std::ios::binary);
        data.assign(std::istreambuf_iterator<char>(in), {});
        const size_t head = Long(0x3c);
        if (Word(0) != 0x5a4d) return;
        if (Long(head) == 0x4550) Wide(head);
        else if (Word(head) == 0x454e) Narrow(head);
    }
    // The icon by its place in the file, in exactly this size and its most colours.
    bool Icon(unsigned number, int size, Picture &out) const
    {
        const auto groups = found.find(14);
        if (groups == found.end() || number >= groups->second.size()) return false;
        const auto [at, length] = groups->second[number].second;
        unsigned best = 0;
        for (size_t entry = at + 6, n = Word(at + 4); n-- && entry + 14 <= at + length; entry += 14)
        {
            const auto *image = Find(3, Word(entry + 12));
            if (!image || int(Long(image->first + 4)) != size || Word(image->first + 14) <= best) continue;
            if (Read(image->first, image->second, true, out)) best = Word(image->first + 14);
        }
        return best;
    }
    // A pointer by its number: its first picture and where it points.
    bool Pointer(unsigned id, Picture &out, int &x, int &y) const
    {
        const auto *group = Find(12, id);
        const auto *image = group && group->second >= 20 ? Find(1, Word(group->first + 18)) : nullptr;
        if (!image || image->second < 44 || !Read(image->first + 4, image->second - 4, true, out)) return false;
        x = int(Word(image->first)); y = int(Word(image->first + 2));
        return true;
    }
    // One picture of a strip; `clear` is the colour that is not drawn.
    bool Tile(unsigned id, int size, int number, unsigned clear, Picture &out) const
    {
        const auto *image = Find(2, id);
        Picture strip;
        if (!image || !Read(image->first, image->second, false, strip) || strip.h < size || (number + 1) * size > strip.w) return false;
        out = Picture::Blank(size, size);
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x)
            if (const unsigned c = strip.At(number * size + x, y); (c & 0xffffff) != clear) out.To(x, y) = c;
        return true;
    }
};

// A modern logo as an icon of Windows 9x: hard edges, the colours of a screen
// of 256 in a dither, a dark line of its own hue to the upper left and black
// to the lower right.
inline Picture Retro(const GdkPixbuf *from, int size)
{
    // Without its empty border, and with room for the line around it.
    const Picture whole = Picture::From(from);
    int left = whole.w, top = whole.h, right = -1, bottom = -1;
    for (int y = 0; y < whole.h; ++y) for (int x = 0; x < whole.w; ++x)
        if (whole.At(x, y) >> 24 >= 112) { left = std::min(left, x); right = std::max(right, x); top = std::min(top, y); bottom = std::max(bottom, y); }
    if (right < 0) return Picture::Blank(size, size);
    const int w = right - left + 1, h = bottom - top + 1, room = size - 2;
    const int tw = std::max(1, w >= h ? room : room * w / h), th = std::max(1, h >= w ? room : room * h / w);
    GdkPixbuf *cut = gdk_pixbuf_new_subpixbuf(const_cast<GdkPixbuf *>(from), left, top, w, h);
    GdkPixbuf *small = gdk_pixbuf_scale_simple(cut, tw, th, tw < w ? GDK_INTERP_HYPER : GDK_INTERP_NEAREST);
    const Picture fine = Picture::From(small).Padded(size);
    g_object_unref(small); g_object_unref(cut);
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    Picture out = Picture::Blank(size, size);
    const auto solid = [&](int x, int y) { return fine.At(x, y) >> 24 >= 112; };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            if (solid(x, y))
            {
                unsigned colour = 0xff;
                for (int shift = 16; shift >= 0; shift -= 8)
                {
                    // Full strength: Windows drew with clear colours. A dither in
                    // 16 x 16 is only noise.
                    int c = int(fine.At(x, y) >> shift & 255);
                    c = std::clamp((c - 128) * 9 / 8 + 128, 0, 255);
                    const int step = size < 32 ? (c + 25) / 51 : (c * 16 + 51 * bayer[y & 3][x & 3] + 25) / (51 * 16);
                    colour = colour << 8 | unsigned(std::min(step, 5) * 51);
                }
                out.To(x, y) = colour;
            }
            else if (solid(x - 1, y) || solid(x, y - 1) || solid(x - 1, y - 1)) out.To(x, y) = 0xff000000u;
            else
                for (const auto &[nx, ny] : {std::pair{x + 1, y}, std::pair{x, y + 1}})
                    if (solid(nx, ny))
                    {
                        const unsigned c = fine.At(nx, ny);
                        out.To(x, y) = 0xff000000u | (c >> 16 & 255) * 2 / 5 << 16 | (c >> 8 & 255) * 2 / 5 << 8 | (c & 255) * 2 / 5;
                        break;
                    }
        }
    return out;
}

// Which picture of Windows stands for which names. "file:n" is an icon by its
// place, "=n" one of the toolbar of Explorer, "~n" of Internet Explorer. The
// first there is counts.
inline const struct { const char *from, *names; } pictures[] = {
    {"COOL.DLL:11 SHELL32.DLL:3", "folder inode-directory folder-documents folder-download folder-pictures folder-videos folder-publicshare folder-templates stock_folder gtk-directory folder-blue default-folder"},
    {"COOL.DLL:18 SHELL32.DLL:4", "folder-open folder-drag-accept folder-visiting"},
    {"COOL.DLL:24 SHELL32.DLL:36", "folder-applications applications-other applications-all preferences-desktop-default-applications"},
    {"COOL.DLL:28 SHELL32.DLL:15", "computer computer-laptop user-info"},
    {"SHELL32.DLL:34", "user-desktop desktop"},
    {"MYDOCS.DLL:0 SHELL32.DLL:20", "user-home folder-home folder_home"},
    {"SHELL32.DLL:31", "user-trash trash-empty"},
    {"SHELL32.DLL:32", "user-trash-full trash-full"},
    {"SHELL32.DLL:43", "folder-favorites user-bookmarks bookmarks folder-bookmark"},
    {"COOL.DLL:2 SHELL32.DLL:20", "folder-recent"},
    {"COOL.DLL:23 SHELL32.DLL:45", "system-search folder-saved-search kfind catfish"},
    {"SHELL32.DLL:22", "edit-find-user search"},
    {"COOL.DLL:14 SHELL32.DLL:38", "folder-fonts preferences-desktop-font org.gnome.font-viewer kfontview"},
    {"COOL.DLL:12 SHELL32.DLL:35", "preferences-system preferences-desktop org.gnome.Settings gnome-control-center systemsettings preferences-other"},
    {"COOL.DLL:17 SHELL32.DLL:17", "network-workgroup folder-remote network-server gtk-network network preferences-system-network network-wired nm-device-wired"},
    {"COOL.DLL:13 SHELL32.DLL:13", "applications-internet internet-web-browser web-browser text-html-link"},
    {"COOL.DLL:0 SHELL32.DLL:8", "drive-harddisk drive-harddisk-root drive-harddisk-system drive-harddisk-solidstate gtk-harddisk drive-multidisk"},
    {"SHELL32.DLL:7", "drive-removable-media drive-harddisk-usb media-removable media-flash drive-removable-media-usb"},
    {"COOL.DLL:8 SHELL32.DLL:6", "media-floppy drive-floppy"},
    {"COOL.DLL:10 SHELL32.DLL:11", "drive-optical media-optical media-optical-cd media-optical-dvd gtk-cdrom"},
    {"PROGMAN.EXE:13 COOL.DLL:10 SHELL32.DLL:11", "application-vnd.efi.iso application-x-cd-image application-x-iso9660-image application-x-cue application-x-nrg application-x-discjuggler-cd-image"},
    {"COOL.DLL:26 SHELL32.DLL:40", "media-optical-audio folder-music"},
    {"COOL.DLL:1 SHELL32.DLL:9", "folder-network drive-network"},
    {"COOL.DLL:22 SHELL32.DLL:16", "printer printer-network preferences-devices-printer system-config-printer"},
    {"COOL.DLL:25 SHELL32.DLL:23", "help-browser system-help org.gnome.Yelp khelpcenter"},
    {"HH.EXE:0", "help-contents help-faq"},
    {"COOL.DLL:37 SHELL32.DLL:0", "unknown application-octet-stream gtk-file"},
    {"SHELL32.DLL:2", "application-x-executable application-default-icon exec system-run"},
    {"COOL.DLL:38 SHELL32.DLL:63", "text-x-script application-x-shellscript text-x-generic-template application-json application-xml text-xml text-x-python application-x-desktop"},
    {"COOL.DLL:43 SHELL32.DLL:64", "text-x-generic text-plain text text-x-log text-x-readme text-markdown"},
    {"COOL.DLL:36 SHELL32.DLL:66", "application-x-sharedlib application-x-object"},
    {"COOL.DLL:41", "image-x-generic image image-png image-jpeg image-gif image-bmp image-svg+xml"},
    {"COOL.DLL:42 MMSYS.CPL:19", "audio-x-generic audio audio-mpeg audio-x-wav audio-flac"},
    {"COOL.DLL:40 MMSYS.CPL:20", "audio-midi"},
    {"COOL.DLL:44 MMSYS.CPL:21", "video-x-generic video video-mp4 video-x-matroska"},
    {"FONTVIEW.EXE:1", "font-x-generic font-ttf font font-otf"},
    {"SHDOCVW.DLL:10 URL.DLL:0", "text-html application-xhtml+xml"},
    {"WORDPAD.EXE:1 WORDPAD.EXE:0", "x-office-document application-rtf application-msword application-vnd.oasis.opendocument.text"},
    {"KODAKIMG.EXE:1", "image-tiff"},
    {"SYNCUI.DLL:0", "package-x-generic application-zip application-x-compressed-tar application-x-tar application-gzip application-x-archive org.gnome.FileRoller ark file-roller"},
    {"CALC.EXE:0", "accessories-calculator org.gnome.Calculator kcalc gnome-calculator galculator"},
    {"NOTEPAD.EXE:0", "accessories-text-editor org.gnome.TextEditor org.gnome.gedit gedit mousepad org.xfce.mousepad l3afpad featherpad text-editor"},
    {"PIFMGR.DLL:0", "utilities-terminal org.gnome.Terminal org.gnome.Console org.gnome.Ptyxis konsole org.kde.konsole xterm xterm-color mini.xterm terminal org.xfce.terminal lxterminal"},
    {"EXPLORER.EXE:0", "system-file-manager org.gnome.Nautilus nautilus org.kde.dolphin dolphin thunar org.xfce.thunar pcmanfm nemo"},
    {"APPWIZ.CPL:0", "system-software-install system-software-update org.gnome.Software plasmadiscover software-properties"},
    {"MAIN.CPL:6", "input-keyboard preferences-desktop-keyboard"},
    {"MAIN.CPL:0", "input-mouse preferences-desktop-peripherals input-touchpad"},
    {"JOY.CPL:0", "input-gaming applications-games"},
    {"DESK.CPL:1", "preferences-desktop-display preferences-desktop-theme preferences-desktop-wallpaper"},
    {"DESK.CPL:3", "video-display"},
    {"DESK.CPL:5", "audio-card applications-system applications-engineering"},
    {"MMSYS.CPL:3", "preferences-desktop-sound multimedia-volume-control org.pulseaudio.pavucontrol pavucontrol audio-speakers"},
    {"SNDVOL32.EXE:0", "audio-volume-high audio-volume-medium audio-volume-low"},
    {"SNDVOL32.EXE:3", "audio-volume-muted"},
    {"MMSYS.CPL:18", "audio-input-microphone"},
    {"MPLAYER.EXE:0", "applications-multimedia multimedia-player"},
    {"TIMEDATE.CPL:0", "preferences-system-time org.gnome.clocks appointment x-office-calendar"},
    {"SHDOCVW.DLL:25", "calendar org.gnome.Calendar office-calendar view-calendar"},
    {"INTL.CPL:0", "preferences-desktop-locale"},
    {"ACCESS.CPL:0", "preferences-desktop-accessibility"},
    {"POWERCFG.CPL:0", "ac-adapter battery-full-charging"},
    {"POWERCFG.CPL:1", "battery preferences-system-power battery-full battery-good"},
    {"DESK.CPL:0 COOL.DLL:33 SHELL32.DLL:25", "preferences-desktop-screensaver system-suspend"},
    {"PASSWORD.CPL:1", "preferences-desktop-user-password dialog-password seahorse"},
    {"INETCPL.CPL:15", "system-lock-screen changes-prevent channel-secure security-high"},
    {"INETCPL.CPL:11", "system-users preferences-desktop-user"},
    {"SHELL32.DLL:27", "system-shutdown"},
    {"SHELL32.DLL:44", "system-log-out"},
    {"CLEANMGR.EXE:0", "edit-clear edit-clear-all bleachbit"},
    {"TELEPHON.CPL:0", "phone modem"},
    {"PIFMGR.DLL:12", "preferences-desktop-keyboard-shortcuts"},
    {"PIFMGR.DLL:14", "x-office-address-book"},
    {"MSIMN.EXE:0", "emblem-mail internet-mail"},
    {"COMCTL32.DLL:1", "dialog-error"},
    {"COMCTL32.DLL:2", "dialog-information"},
    {"COMCTL32.DLL:3", "dialog-warning emblem-important"},
    {"WINHLP32.EXE:0", "dialog-question"},
    {"=0", "go-previous back"}, {"=1", "go-next forward"}, {"=2", "bookmark-new"}, {"=3", "list-add"}, {"=4", "view-sidebar sidebar-show"},
    {"=5", "edit-cut"}, {"=6", "edit-copy"}, {"=7", "edit-paste"}, {"=8", "edit-undo"}, {"=9", "edit-redo"}, {"=10", "edit-delete list-remove"},
    {"=11", "document-new"}, {"=12", "document-open"}, {"=13", "document-save document-save-as"}, {"=14", "document-print-preview document-preview"},
    {"=15", "document-properties document-edit"}, {"=16", "help-contextual"}, {"=17", "edit-find"}, {"=18", "edit-find-replace"}, {"=19", "document-print"},
    {"=20", "view-grid view-list-icons"}, {"=22", "view-list view-list-compact"}, {"=23", "view-list-details"}, {"=28", "go-up"}, {"=31", "folder-new"},
    {"~2", "process-stop"}, {"~3", "view-refresh"}, {"~4", "go-home"}, {"~8", "format-text-larger"}, {"~12", "document-open-recent view-history"}, {"~13", "mail-send mail-message-new mail-unread"}};

inline fs::path Folder() { return fs::path(g_get_user_data_dir()) / "icons" / Theme; }
// The logos are in folders of their own: they stay when the rest is written anew.
inline fs::path File(const std::string &name, int size, bool logo = false) { return Folder() / ((logo ? "logo" : "") + std::to_string(size)) / (name + ".png"); }
inline constexpr int sizes[] = {16, 22, 24, 32, 48};
inline bool Save(const Picture &picture, const std::string &name, bool logo = false)
{
    return gdk_pixbuf_save(picture.Made().get(), File(name, picture.w, logo).c_str(), "png", nullptr, nullptr);
}
// The icon of Windows of this name, if it has one.
inline Pixbuf Real(const std::string &name, int size)
{
    if (name.empty() || name.find('/') != std::string::npos) return {};
    return Pixbuf(gdk_pixbuf_new_from_file(File(name, size).c_str(), nullptr), [](GdkPixbuf *q) { if (q) g_object_unref(q); });
}
// `image` as Windows would have it; one that already is stays as it is.
inline Pixbuf Drawn(const Pixbuf &image, int size)
{
    if (!image) return image;
    const Picture now = Picture::From(image.get());
    if (now.w == size && now.h == size && std::all_of(now.argb.begin(), now.argb.end(), [](unsigned c) { return c >> 24 == 0 || c >> 24 == 255; })) return image;
    return Retro(image.get(), size).Made();
}
// `drive` is the folder of drive C:, `base` the theme for what Windows has not.
inline bool Write(const fs::path &drive, const std::string &base)
{
    std::error_code error;
    std::map<std::string, fs::path> files; // the names Windows uses, in capitals
    for (const char *folder : {"windows", "windows/system", "program files/accessories", "program files/outlook express"})
    {
        fs::path at = drive;
        std::istringstream parts(folder);
        for (std::string part; std::getline(parts, part, '/') && !at.empty();)
        {
            fs::path next;
            for (const auto &entry : fs::directory_iterator(at, error)) if (!g_ascii_strcasecmp(entry.path().filename().c_str(), part.c_str())) next = entry.path();
            at = next;
        }
        if (at.empty()) continue;
        for (const auto &entry : fs::directory_iterator(at, error))
        {
            gchar *name = g_ascii_strup(entry.path().filename().c_str(), -1);
            files.emplace(name, entry.path());
            g_free(name);
        }
    }
    // Drawn from the same files by the same program, they are there already.
    std::string from = base + "\n" + drive.string();
    const auto made = [&](const fs::path &path) { from += "\n" + path.string() + " " + std::to_string(fs::file_size(path, error)) + " " + std::to_string(fs::last_write_time(path, error).time_since_epoch().count()); };
    made(fs::read_symlink("/proc/self/exe", error));
    for (const auto &entry : pictures)
    {
        std::istringstream sources(entry.from);
        for (std::string source; sources >> source;)
            if (const auto file = files.find(source[0] == '~' || source[0] == '=' ? "BROWSEUI.DLL" : source.substr(0, source.find(':'))); file != files.end()) made(file->second);
    }
    gchar *sum = g_compute_checksum_for_string(G_CHECKSUM_SHA256, from.c_str(), -1), *before = nullptr;
    const std::string mark = std::string("# ") + sum + "\n", file = Folder() / "index.theme";
    g_free(sum);
    const bool same = g_file_get_contents(file.c_str(), &before, nullptr, nullptr) && g_str_has_prefix(before, mark.c_str());
    g_free(before);
    if (same) return true;
    fs::remove(file, error); // stopped halfway, the next login begins again
    std::string list, body;
    for (const bool logo : {false, true})
        for (const int size : sizes)
        {
            const fs::path folder = File("", size, logo).parent_path();
            const std::string name = folder.filename();
            if (!logo) fs::remove_all(folder, error);
            fs::create_directories(folder, error);
            list += (list.empty() ? "" : ",") + name;
            body += "\n[" + name + "]\nSize=" + std::to_string(size) + "\nType=Fixed\n";
        }
    std::map<std::string, Program> programs;
    const auto open = [&](const std::string &name) -> const Program * {
        const auto file = files.find(name);
        return file == files.end() ? nullptr : &programs.try_emplace(name, file->second).first->second;
    };
    unsigned written = 0;
    for (const auto &entry : pictures)
    {
        std::map<int, Picture> got;
        std::istringstream sources(entry.from);
        for (std::string source; got.empty() && sources >> source;)
        {
            Picture picture;
            if (const bool internet = source[0] == '~'; internet || source[0] == '=')
            {
                const Program *explorer = open("BROWSEUI.DLL");
                if (explorer && explorer->Tile(internet ? 268 : 279, 16, atoi(source.c_str() + 1), 0xff00ff, picture)) got[16] = picture;
                if (explorer && explorer->Tile(internet ? 266 : 277, 20, atoi(source.c_str() + 1), 0xff00ff, picture)) got[22] = picture.Padded(22), got[24] = picture.Padded(24);
                continue;
            }
            const size_t colon = source.find(':');
            const Program *program = open(source.substr(0, colon));
            const unsigned number = unsigned(atoi(source.c_str() + colon + 1));
            for (const int size : {16, 32, 48}) if (program && program->Icon(number, size, picture)) got[size] = picture;
            if (got.count(32) && !got.count(16)) got[16] = Retro(got[32].Made().get(), 16);
            if (got.count(16)) got[22] = got[16].Padded(22), got[24] = got[16].Padded(24);
        }
        std::istringstream names(entry.names);
        for (std::string name; names >> name;)
            for (const auto &[size, picture] : got)
                // Toolbars of today ask for the "symbolic" ones.
                for (const char *kind : {"", "-symbolic"}) if (size < 32 || !*kind) written += Save(picture, name + kind);
    }
    const std::string index = mark + "[Icon Theme]\nName=" + Theme + "\nComment=The icons of Windows\nHidden=true\nInherits=" + base + ",Adwaita,breeze,hicolor\nDirectories=" + list + "\n" + body;
    return written && g_file_set_contents(file.c_str(), index.c_str(), -1, nullptr);
}
} // namespace LinuxIcons

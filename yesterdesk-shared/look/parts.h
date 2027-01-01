// SPDX-License-Identifier: GPL-2.0-or-later
// The parts of a visual style of Windows (Luna, Aero), each in each state, as
// yesterdesk-nt/session/look.c draws them, and the sheets that are written for
// them: themed.css for GTK 3 and 4, themed.gtkrc for GTK 2.
// A part is called after its class, its number and that of its state in
// Windows' vsstyle.h: BUTTON-1-3 is a push button that is held down.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <map>
#include <sstream>
#include <string>
namespace LinuxLook
{
struct Part
{
    int width = 0, height = 0;
    int top = 0, right = 0, bottom = 0, left = 0; // the edges that keep their size
    bool tile = false;                            // what is between them repeats
    int text = -1, border = -1;                   // 00RRGGBB, or none
    std::string dots;                             // RGBA
};
struct Parts : std::map<std::string, Part>
{
    // "BUTTON-1-3", or "BUTTON-1" for any state.
    bool Has(const std::string &name) const
    {
        if (count(name) || (name == "THEMED" && !empty())) return true;
        const auto next = lower_bound(name + "-");
        return next != end() && !next->first.compare(0, name.size() + 1, name + "-");
    }
};
// A line of look.txt and its dots in `raw`, from `at` on; false for one that is wrong.
inline bool ReadPart(Parts &parts, const std::string &line, const std::string &raw, size_t &at)
{
    Part part;
    char name[64];
    int tile = 0;
    if (sscanf(line.c_str(), "part %63s %d %d %d %d %d %d %d %d %d", name, &part.width, &part.height, &part.top, &part.right, &part.bottom, &part.left,
            &tile, &part.text, &part.border) != 10 || part.width < 1 || part.height < 1 || part.width > 1024 || part.height > 1024) return false;
    const size_t size = size_t(part.width) * size_t(part.height) * 4;
    if (raw.size() < at || raw.size() - at < size) return false;
    part.tile = tile;
    part.dots = raw.substr(at, size);
    at += size;
    for (size_t i = 0; i < size; i += 4) std::swap(part.dots[i], part.dots[i + 2]);
    // Some styles have edges that meet or cross; a dot is left between them.
    const auto fit = [](int &near, int &far, int whole) {
        near = std::clamp(near, 0, whole - 1);
        far = std::clamp(far, 0, whole - 1 - near);
    };
    fit(part.top, part.bottom, part.height);
    fit(part.left, part.right, part.width);
    parts[name] = std::move(part);
    return true;
}
// Of the sides and the bottom of a window's frame one picture, FRAME-1 and
// FRAME-2 (of a window in the back). Returns how wide it is, or 0 for none.
inline int Frames(Parts &parts)
{
    int edge = 0;
    for (const std::string state : {"-1", "-2"})
    {
        const auto left = parts.find("WINDOW-7" + state), right = parts.find("WINDOW-8" + state), bottom = parts.find("WINDOW-9" + state);
        if (left == parts.end() || right == parts.end() || bottom == parts.end()) return 0;
        const Part &l = left->second, &r = right->second, &b = bottom->second;
        Part frame;
        frame.left = std::max(b.left, l.width); frame.right = std::max(b.right, r.width);
        frame.width = frame.left + frame.right + 1; frame.height = b.height + 2; frame.bottom = b.height; frame.top = 1;
        frame.dots.assign(size_t(frame.width) * 8, 0);
        for (int down = 0; down < 2; ++down)
        {
            frame.dots.replace(size_t(down * frame.width) * 4, size_t(l.width) * 4, l.dots, size_t(l.height / 2 * l.width) * 4, size_t(l.width) * 4);
            frame.dots.replace(size_t(down * frame.width + frame.width - r.width) * 4, size_t(r.width) * 4, r.dots, size_t(r.height / 2 * r.width) * 4, size_t(r.width) * 4);
        }
        for (int down = 0; down < b.height; ++down)
            for (int across = 0; across < frame.width; ++across)
            {
                const int end = across - (frame.width - b.right);
                frame.dots += b.dots.substr(size_t(down * b.width + (across < b.left ? across : end >= 0 ? b.width - b.right + end : b.left)) * 4, 4);
            }
        parts["FRAME" + state] = std::move(frame);
        edge = l.width;
    }
    return edge;
}
// What GTK 2 needs in one picture: the groove of a slider as high as its handle,
// a menu of these two colours (edge < 0: with the edge of before), and the line of a
// group box.
inline void Composed(Parts &parts, int menu, int edge)
{
    for (const char *number : {"1", "2"})
    {
        const auto groove = parts.find(std::string("TRACKBAR-") + number + "-1");
        if (groove == parts.end()) continue;
        const Part &g = groove->second;
        const bool upright = *number == '2';
        Part out;
        out.width = upright ? 21 : g.width; out.height = upright ? g.height : 21;
        const int x = upright ? (21 - g.width) / 2 : 0, y = upright ? 0 : (21 - g.height) / 2;
        if (x < 0 || y < 0) continue;
        out.left = upright ? x + g.width : g.left; out.right = upright ? 20 - out.left : g.right;
        out.top = upright ? g.top : y + g.height; out.bottom = upright ? g.bottom : 20 - out.top;
        out.dots.assign(size_t(out.width) * size_t(out.height) * 4, 0);
        for (int down = 0; down < g.height; ++down)
            out.dots.replace(size_t((y + down) * out.width + x) * 4, size_t(g.width) * 4, g.dots, size_t(down * g.width) * 4, size_t(g.width) * 4);
        parts[std::string("GROOVE-") + number] = std::move(out);
    }
    // The line of a group box on both sides of its name.
    if (const auto group = parts.find("BUTTON-4-1"); group != parts.end() && group->second.height > 2)
        for (const int side : {0, 1})
        {
            const Part &g = group->second;
            Part out;
            out.width = side ? g.width - g.width / 2 : g.width / 2; out.height = 2;
            if (out.width < 1) break;
            for (int down = 0; down < 2; ++down) out.dots += g.dots.substr(size_t(down * g.width + (side ? g.width / 2 : 0)) * 4, size_t(out.width) * 4);
            parts[side ? "GROUPTOP-2" : "GROUPTOP-1"] = std::move(out);
        }
    if (edge < 0) return;
    Part frame;
    frame.width = frame.height = 3; frame.top = frame.right = frame.bottom = frame.left = 1;
    for (int i = 0; i < 9; ++i)
        for (const int shift : {16, 8, 0, -1}) frame.dots += char(shift < 0 ? 255 : (i == 4 ? menu : edge) >> shift & 255);
    parts["MENUFRAME-1"] = std::move(frame);
}
inline bool Save(const Part &part, int x, int y, int width, int height, const std::filesystem::path &file)
{
    GdkPixbuf *all = gdk_pixbuf_new_from_data(reinterpret_cast<const guchar *>(part.dots.data()), GDK_COLORSPACE_RGB, TRUE, 8, part.width, part.height, part.width * 4, nullptr, nullptr);
    GdkPixbuf *piece = gdk_pixbuf_new_subpixbuf(all, x, y, width, height);
    const bool saved = gdk_pixbuf_save(piece, file.c_str(), "png", nullptr, "compression", "1", nullptr);
    g_object_unref(piece); g_object_unref(all);
    return saved;
}
// The pictures in `folder`, and the list of them for the Qt style.
inline bool Save(const Parts &parts, const std::filesystem::path &folder)
{
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::string list;
    for (const auto &[name, part] : parts)
    {
        if (!Save(part, 0, 0, part.width, part.height, folder / (name + ".png"))) return false;
        char line[200];
        snprintf(line, sizeof line, "%s=%d %d %d %d %d %d\n", name.c_str(), part.top, part.right, part.bottom, part.left, part.tile, part.text);
        list += line;
    }
    return g_file_set_contents((folder / "parts.ini").c_str(), list.data(), gssize(list.size()), nullptr);
}
// A sheet with what the style has. In it, for a part NAME:
//   @part(NAME)        the background of a control, its edges as wide as in the picture;
//                      @part(NAME, open) without the one at the top
//   @line(NAME)        that one alone, at the bottom
//   @picture(NAME)     a background of that very size, in the middle
//   @icon(NAME, 14x17) an icon of that size with it at the place of a tree's
//   @grip(NAME, MARK)  a handle of a scroll bar, with the marks of its middle
//   @text(NAME) @edge(NAME)  the colour of its text or its border
//   @image(NAME, MARK) for GTK 2: the picture, its edges and what is in its middle,
//                      or @image(NAME, tile) for one that repeats;
//                      without it the whole line goes
// A style without the part leaves the line that gtk.css has for it. A line that
// has "/* if NAME */" or "/* unless NAME */" is for styles with or without it.
inline std::string Expand(const std::string &sheet, const Parts &parts, const std::filesystem::path &folder)
{
    std::string out;
    std::istringstream lines(sheet);
    for (std::string line; std::getline(lines, line);)
    {
        bool wanted = true;
        for (const auto &[word, want] : {std::pair<const char *, bool>{"/* if ", true}, {"/* unless ", false}})
            if (const size_t at = line.find(word); at != std::string::npos)
            {
                const size_t from = at + strlen(word);
                wanted = wanted && parts.Has(line.substr(from, line.find(' ', from) - from)) == want;
            }
        if (!wanted) continue;
        for (size_t at = 0; (at = line.find('@', at)) != std::string::npos;)
        {
            const size_t open = line.find('(', at), close = line.find(')', at);
            const std::string what = open == std::string::npos || close == std::string::npos ? "" : line.substr(at + 1, open - at - 1);
            if (what != "part" && what != "picture" && what != "grip" && what != "icon" && what != "text" && what != "edge" && what != "image" && what != "line") { ++at; continue; }
            std::string name = line.substr(open + 1, close - open - 1), mark;
            if (const size_t comma = name.find(", "); comma != std::string::npos) { mark = name.substr(comma + 2); name.erase(comma); }
            std::string text;
            char css[1000] = "";
            if (const auto found = parts.find(name); found != parts.end())
            {
                const Part &p = found->second;
                const char *n = name.c_str();
                if (what == "part")
                {
                    // GTK draws the edges of a border-image alone. What they leave is a colour or a strip
                    // of the part as its background, kept off where the part is see-through.
                    const int x = p.left + (p.width - p.left - p.right) / 2, y = p.top + (p.height - p.top - p.bottom) / 2;
                    const auto dot = [&](int across, int down) { return p.dots.substr(size_t(down * p.width + across) * 4, 4); };
                    const std::string middle = dot(x, y);
                    bool plain = true;
                    for (int down = p.top; down < p.height - p.bottom; ++down)
                        for (int across = p.left; across < p.width - p.right; ++across) plain = plain && dot(across, down) == middle;
                    const auto level = [&](size_t i) { return int(static_cast<unsigned char>(middle[i])); };
                    if (plain) snprintf(css, sizeof css, "background: rgba(%d,%d,%d,%.3f)", level(0), level(1), level(2), level(3) / 255.0);
                    else
                    {
                        // 64 times, as GTK 3 fades a picture that it stretches at its ends.
                        Part strip;
                        const bool columns = p.top || p.bottom;
                        strip.width = columns ? 64 : p.width; strip.height = columns ? p.height - (mark == "open" ? p.top : 0) : 64;
                        for (int down = 0; down < strip.height; ++down)
                            for (int across = 0; across < strip.width; ++across) strip.dots += columns ? dot(x, p.height - strip.height + down) : dot(across, y);
                        Save(strip, 0, 0, strip.width, strip.height, folder / (name + mark + "-back.png"));
                        snprintf(css, sizeof css, "background: url(\"../parts/%s%s-back.png\") 0 0 / 100%% 100%% no-repeat border-box", n, mark.c_str());
                    }
                    const auto clear = [&](int across, int down) { return static_cast<unsigned char>(p.dots[size_t(down * p.width + across) * 4 + 3]) < 128; };
                    int left = 0, right = 0, first = 0, last = p.height - 1, upper = 0, lower = 0;
                    while (left < p.left && clear(left, y)) ++left;
                    while (right < p.right && clear(p.width - 1 - right, y)) ++right;
                    while (first < p.top && clear(x, first)) ++first;
                    while (last > y && clear(x, last)) --last;
                    while (left + upper < p.left && clear(left + upper, first)) ++upper;
                    while (left + lower < p.left && clear(left + lower, last)) ++lower;
                    upper += upper > 0; lower += lower > 0;
                    snprintf(css + strlen(css), sizeof css - strlen(css), "; border-radius: %dpx %dpx %dpx %dpx; border-color: transparent; box-shadow: none; "
                        "border-image: url(\"../parts/%s.png\") %d %d %d %d / %dpx %dpx %dpx %dpx %s", upper, upper, lower, lower, n, p.top, p.right, p.bottom, p.left, mark == "open" ? 0 : p.top, p.right, p.bottom, p.left, p.tile ? "repeat" : "stretch");
                    if (left || right) snprintf(css + strlen(css), sizeof css - strlen(css), "; background-clip: padding-box; border-style: solid; border-width: 0 %dpx 0 %dpx", right, left);
                }
                else if (what == "picture")
                    snprintf(css, sizeof css, "border-image: none; background: transparent url(\"../parts/%s.png\") no-repeat center; background-size: %dpx %dpx; border-color: transparent; box-shadow: none", n, p.width, p.height);
                else if (what == "image")
                    snprintf(css, sizeof css, "file = \"../parts/%s.png\" border = { %d, %d, %d, %d } stretch = %s%s%s%s", n, p.left, p.right, p.top, p.bottom, mark == "tile" ? "FALSE" : "TRUE",
                        parts.count(mark) ? " overlay_file = \"../parts/" : "", parts.count(mark) ? mark.c_str() : "", parts.count(mark) ? ".png\" overlay_stretch = FALSE" : "");
                else if (const size_t top = size_t(p.width / 2) * 4; what == "line")
                {
                    const auto level = [&](size_t i) { return int(static_cast<unsigned char>(p.dots[top + i])); };
                    snprintf(css, sizeof css, "background: linear-gradient(rgb(%d,%d,%d), rgb(%d,%d,%d)) no-repeat 0 100%% / 100%% 1px", level(0), level(1), level(2), level(0), level(1), level(2));
                }
                else if (what == "text" && p.text >= 0) snprintf(css, sizeof css, "color: #%06x", p.text);
                else if (what == "edge" && p.border >= 0) snprintf(css, sizeof css, "border-color: #%06x", p.border);
                else if (int w = 0, h = 0; what == "icon" && sscanf(mark.c_str(), "%dx%d", &w, &h) == 2 && w >= p.width + 2 && h >= p.height)
                {
                    Part icon;
                    icon.width = w; icon.height = h; icon.dots.assign(size_t(w) * size_t(h) * 4, 0);
                    for (int y = 0; y < p.height; ++y)
                        icon.dots.replace(size_t((y + (h - p.height + 1) / 2) * w + 2) * 4, size_t(p.width) * 4, p.dots, size_t(y * p.width) * 4, size_t(p.width) * 4);
                    Save(icon, 0, 0, w, h, folder / (name + "-" + mark + ".png"));
                    snprintf(css, sizeof css, "-gtk-icon-source: url(\"../parts/%s-%s.png\")", n, mark.c_str());
                }
                else if (const auto grip = parts.find(mark); what == "grip")
                {
                    // Its ends, and between them one row of it as often as it takes.
                    const bool upright = p.height > p.width;
                    const int first = upright ? p.top : p.left, last = upright ? p.bottom : p.right, length = upright ? p.height : p.width, across = upright ? p.width : p.height;
                    const auto piece = [&](const char *end, int from, int size) {
                        Save(p, upright ? 0 : from, upright ? from : 0, upright ? across : size, upright ? size : across, folder / (name + end + ".png"));
                    };
                    if (first < 1 || last < 1) { line.erase(at, close + 1 - at); continue; }
                    piece("-first", 0, first); piece("-last", length - last, last);
                    Part middle;
                    middle.width = upright ? across : 64; middle.height = upright ? 64 : across;
                    for (int down = 0; down < middle.height; ++down)
                        for (int over = 0; over < middle.width; ++over) middle.dots += p.dots.substr(size_t((upright ? length / 2 : down) * p.width + (upright ? over : length / 2)) * 4, 4);
                    Save(middle, 0, 0, middle.width, middle.height, folder / (name + "-middle.png"));
                    const char *size = upright ? "%dpx %dpx" : "%2$dpx %1$dpx";
                    char one[40], two[40], three[40] = "0px 0px", picture[100] = "none";
                    snprintf(one, sizeof one, size, across, first); snprintf(two, sizeof two, size, across, last);
                    if (grip != parts.end())
                    {
                        // As wide as the handle: GTK 3 blurs a picture that is half a dot off.
                        const Part &m = grip->second;
                        Part whole;
                        whole.width = upright ? across : m.width; whole.height = upright ? m.height : across;
                        whole.dots.assign(size_t(whole.width) * size_t(whole.height) * 4, 0);
                        for (int y = 0; y < m.height && m.width <= whole.width && m.height <= whole.height; ++y)
                            whole.dots.replace(size_t((y + (whole.height - m.height) / 2) * whole.width + (whole.width - m.width) / 2) * 4, size_t(m.width) * 4, m.dots, size_t(y * m.width) * 4, size_t(m.width) * 4);
                        Save(whole, 0, 0, whole.width, whole.height, folder / (mark + "-wide.png"));
                        snprintf(picture, sizeof picture, "url(\"../parts/%s-wide.png\")", mark.c_str());
                        snprintf(three, sizeof three, "%dpx %dpx", whole.width, whole.height);
                    }
                    snprintf(css, sizeof css, "background-color: transparent; box-shadow: none; border-style: solid; border-color: transparent; border-width: %s; "
                        "background-image: %s, url(\"../parts/%s-first.png\"), url(\"../parts/%s-last.png\"), url(\"../parts/%s-middle.png\"); background-size: %s, %s, %s, 100%% 100%%; "
                        "background-position: center, %s, %s, 0 0; background-repeat: no-repeat; background-origin: border-box, border-box, border-box, padding-box; background-clip: border-box, border-box, border-box, padding-box",
                        (upright ? std::to_string(first) + "px 0 " + std::to_string(last) + "px 0" : "0 " + std::to_string(last) + "px 0 " + std::to_string(first) + "px").c_str(),
                        picture, n, n, n, three, one, two, upright ? "top" : "left", upright ? "bottom" : "right");
                }
            }
            if (what == "image" && !*css) { line.clear(); break; }
            // Without what it asked for the whole declaration goes.
            line.replace(at, close + 1 - at + (!*css && line[close + 1] == ';'), css);
            at += strlen(css);
        }
        out += line + "\n";
    }
    return out;
}
}

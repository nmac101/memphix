// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// MS Sans Serif, Fixedsys and the other bitmap fonts of Windows for Linux
// programs. They show no such fonts, so this makes a TrueType font of the bitmaps
// in C:\WINDOWS\FONTS\*.FON: each size as an embedded bitmap, and one of
// them as outlines for what has no bitmap. GTK takes the widths of all sizes from
// that one, so it is the size that is used most.
#include <algorithm>
#include <array>
#include <cstring>
#include <glib.h>
#include <map>
#include <string>
#include <vector>
namespace LinuxSansFont
{
inline constexpr char Family[] = "MS Sans Serif";
struct Glyph { unsigned width = 0; std::vector<std::vector<bool>> rows; };
struct Strike { unsigned ascent = 0, height = 0, em = 0; std::map<unsigned, Glyph> glyphs; };
using Strikes = std::map<unsigned, Strike>; // by points
// Adds the fonts of one .FON, or those with that name; characters that are there already stay.
inline void Read(Strikes &strikes, const std::string &file, const std::string &family = {})
{
    const auto byte = [&](size_t at) { return at < file.size() ? unsigned((unsigned char)file[at]) : 0u; };
    const auto word = [&](size_t at) { return byte(at) | byte(at + 1) << 8; };
    const auto wide = [&](size_t at) { return size_t(word(at)) | size_t(word(at + 2)) << 16; };
    const size_t ne = wide(0x3c);
    if (word(0) != 0x5a4d || word(ne) != 0x454e) return;
    size_t at = ne + word(ne + 0x24);
    const unsigned shift = word(at) & 15; at += 2;
    for (; word(at); )
    {
        const unsigned type = word(at), count = word(at + 2); at += 8;
        for (unsigned i = 0; i < count && at < file.size(); ++i, at += 12)
        {
            const size_t font = size_t(word(at)) << shift;
            const unsigned version = word(font), first = byte(font + 95), last = byte(font + 96), entry = version == 0x300 ? 6 : 4;
            if (type != 0x8008 || (version != 0x200 && version != 0x300) || last < first) continue;
            if (const size_t name = font + wide(font + 105); !family.empty() && (name >= file.size() || file.compare(name, family.size() + 1, family.c_str(), family.size() + 1))) continue;
            Strike &strike = strikes[word(font + 68)];
            const unsigned height = word(font + 88);
            if (!height || height > 100 || (strike.height && strike.height != height)) continue;
            strike.height = height; strike.ascent = word(font + 74); strike.em = height - std::min(word(font + 76), height - 1);
            const char *page = "CP1252";
            switch (byte(font + 85))
            {
            case 255: page = "CP437"; break; case 238: page = "CP1250"; break; case 204: page = "CP1251"; break; case 161: page = "CP1253"; break;
            case 162: page = "CP1254"; break; case 177: page = "CP1255"; break; case 178: page = "CP1256"; break; case 186: page = "CP1257"; break;
            }
            const auto glyph = [&](unsigned index) {
                const size_t place = font + (version == 0x300 ? 148 : 118) + size_t(index) * entry;
                const size_t bits = font + (entry == 6 ? wide(place + 2) : word(place + 2));
                Glyph out; out.width = std::min(word(place), 100u);
                out.rows.assign(height, std::vector<bool>(out.width));
                for (unsigned y = 0; y < height; ++y)
                    for (unsigned x = 0; x < out.width; ++x) out.rows[y][x] = byte(bits + size_t(x / 8) * height + y) >> (7 - x % 8) & 1;
                return out;
            };
            const Glyph none = glyph(byte(font + 97)); // the box of a character that the font lacks
            for (unsigned c = std::max(first, 32u); c <= last; ++c)
            {
                Glyph one = glyph(c - first);
                if (c != 32 && (c - first == byte(font + 97) || one.rows == none.rows)) continue; // that box may be blank as a space
                const char text = char(c);
                if (gchar *utf8 = g_convert(&text, 1, "UTF-8", page, nullptr, nullptr, nullptr))
                { strike.glyphs.emplace(g_utf8_get_char(utf8), std::move(one)); g_free(utf8); }
            }
        }
    }
}
class Writer
{
public:
    std::string data;
    void Byte(int v) { data += char(v); }
    void Word(int v) { Byte(v >> 8); Byte(v); }
    void Wide(unsigned v) { Word(int(v >> 16)); Word(int(v & 0xffff)); }
};
// The TrueType file, or nothing. A bold letter is drawn twice, a pixel apart, as GDI does it.
inline std::string Make(const Strikes &from, bool bold, const std::string &family = Family, unsigned main = 0)
{
    if (from.empty() || from.begin()->second.glyphs.empty()) return {};
    Strikes strikes = from;
    std::vector<unsigned> codes{0};
    for (const auto &[code, glyph] : from.begin()->second.glyphs)
    {
        bool everywhere = code < 0x10000;
        for (const auto &[points, strike] : from) everywhere &= strike.glyphs.count(code) != 0;
        if (everywhere) codes.push_back(code);
    }
    if (codes.size() < 2) return {};
    for (auto &[points, strike] : strikes)
    {
        // Glyph 0: an empty box, as wide as the letters if those are all alike.
        const unsigned first = strike.glyphs.at(codes[1]).width, wide = strike.em / 2 + 1;
        bool alike = true; for (const unsigned code : codes) alike &= !code || strike.glyphs.at(code).width == first;
        Glyph &box = strike.glyphs[0];
        box.width = alike ? std::max(first, wide) : wide + 1; box.rows.assign(strike.height, std::vector<bool>(box.width));
        for (unsigned y = strike.ascent > strike.em * 3 / 4 ? strike.ascent - strike.em * 3 / 4 : 0; y < strike.ascent; ++y)
            for (unsigned x = 0; x < wide; ++x) box.rows[y][x] = !x || x == wide - 1 || y == strike.ascent - 1 || y == strike.ascent - strike.em * 3 / 4;
        if (bold) for (auto &[code, glyph] : strike.glyphs)
        {
            ++glyph.width;
            for (auto &row : glyph.rows) { row.push_back(false); for (size_t x = row.size() - 1; x; --x) if (row[x - 1]) row[x] = true; }
        }
    }
    const auto chosen = strikes.find(main);
    const Strike &small = (chosen == strikes.end() ? strikes.begin() : chosen)->second;
    const int unit = 64, em = int(small.em) * unit, ascent = int(small.ascent) * unit, descent = int(small.height - small.ascent) * unit, count = int(codes.size());
    std::map<std::string, Writer> table;
    Writer &glyf = table["glyf"], &loca = table["loca"], &hmtx = table["hmtx"];
    bool fixed = true; // as terminals want it
    for (const unsigned code : codes) fixed &= small.glyphs.at(code).width == small.glyphs.at(codes[1]).width;
    int widest = 0, points_most = 0, contours_most = 0;
    for (const unsigned code : codes)
    {
        const Glyph &glyph = small.glyphs.at(code);
        // One rectangle for each run of dots.
        std::vector<std::array<int, 4>> runs;
        for (int y = 0; y < int(small.height); ++y)
            for (int x = 0; x < int(glyph.width); ++x)
                if (glyph.rows[y][x])
                {
                    const int start = x; while (x < int(glyph.width) && glyph.rows[y][x]) ++x;
                    runs.push_back({start * unit, ascent - (y + 1) * unit, x * unit, ascent - y * unit});
                }
        loca.Wide(unsigned(glyf.data.size()));
        std::array<int, 4> all{0, 0, 0, 0};
        if (!runs.empty())
        {
            all = runs[0];
            for (const auto &r : runs) all = {std::min(all[0], r[0]), std::min(all[1], r[1]), std::max(all[2], r[2]), std::max(all[3], r[3])};
            glyf.Word(int(runs.size())); for (const int v : all) glyf.Word(v);
            for (size_t i = 0; i < runs.size(); ++i) glyf.Word(int(i) * 4 + 3);
            glyf.Word(0);
            for (size_t i = 0; i < runs.size() * 4; ++i) glyf.Byte(1);
            int was = 0; for (const auto &r : runs) for (const int x : {r[0], r[0], r[2], r[2]}) { glyf.Word(x - was); was = x; }
            was = 0; for (const auto &r : runs) for (const int y : {r[1], r[3], r[3], r[1]}) { glyf.Word(y - was); was = y; }
            while (glyf.data.size() % 4) glyf.Byte(0);
        }
        hmtx.Word(int(glyph.width) * unit); hmtx.Word(all[0]);
        widest = std::max(widest, int(glyph.width) * unit);
        contours_most = std::max(contours_most, int(runs.size())); points_most = std::max(points_most, int(runs.size()) * 4);
    }
    loca.Wide(unsigned(glyf.data.size()));
    Writer &head = table["head"];
    head.Wide(0x10000); head.Wide(0x10000); head.Wide(0); head.Wide(0x5f0f3cf5); head.Word(3); head.Word(em); for (int i = 0; i < 4; ++i) head.Wide(0);
    head.Word(0); head.Word(-descent); head.Word(widest); head.Word(ascent); head.Word(bold); head.Word(6); head.Word(2); head.Word(1); head.Word(0);
    Writer &hhea = table["hhea"];
    hhea.Wide(0x10000); hhea.Word(ascent); hhea.Word(-descent); hhea.Word(0); hhea.Word(widest); hhea.Word(0); hhea.Word(0); hhea.Word(widest); hhea.Word(1);
    for (int i = 0; i < 7; ++i) hhea.Word(0);
    hhea.Word(count);
    Writer &maxp = table["maxp"];
    maxp.Wide(0x10000); for (const int v : {count, points_most, contours_most, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0}) maxp.Word(v);
    Writer &os2 = table["OS/2"];
    for (const int v : {3, em / 2, bold ? 700 : 400, 5, 0, em / 2, em / 2, 0, em / 8, em / 2, em / 2, 0, em / 2, unit, em / 4, 0}) os2.Word(v);
    for (const int v : {2, 11, bold ? 7 : 6, 4, 2, 2, 2, 2, 2, 4}) os2.Byte(v); // sans serif
    for (const unsigned v : {3u, 0u, 0u, 0u}) os2.Wide(v);
    os2.data += "MPHX";
    for (const int v : {bold ? 0x20 : 0x40, int(codes[1]), int(codes.back()), ascent, -descent, 0, ascent, descent}) os2.Word(v);
    os2.Wide(1); os2.Wide(0); for (const int v : {em / 2, em * 3 / 4, 0, 32, 1}) os2.Word(v);
    Writer &post = table["post"]; post.Wide(0x30000); post.Wide(0); post.Word(-unit); post.Word(unit); post.Wide(fixed); for (int i = 0; i < 4; ++i) post.Wide(0);
    Writer &name = table["name"];
    const std::string style = bold ? "Bold" : "Regular", full = family + (bold ? " Bold" : "");
    std::string script; for (const char c : full) if (c != ' ') script += c;
    const std::pair<int, std::string> names[] = {{1, family}, {2, style}, {3, "Yesterdesk " + full}, {4, full}, {5, "Version 1.0"}, {6, script}};
    name.Word(0); name.Word(6); name.Word(6 + 6 * 12);
    int where = 0;
    for (const auto &[id, text] : names) { for (const int v : {3, 1, 0x409, id, int(text.size()) * 2, where}) name.Word(v); where += int(text.size()) * 2; }
    for (const auto &[id, text] : names) for (const char c : text) name.Word(c);
    // Characters by runs of neighbours, and the end that format 4 wants.
    std::vector<std::array<int, 3>> ranges;
    for (int i = 1; i < count; ++i)
        if (const int c = int(codes[i]); !ranges.empty() && ranges.back()[1] == c - 1) ranges.back()[1] = c;
        else ranges.push_back({c, c, i - c});
    ranges.push_back({0xffff, 0xffff, 1});
    const int segments = int(ranges.size()); int power = 1, log = 0; while (power * 2 <= segments) power *= 2, ++log;
    Writer &cmap = table["cmap"];
    for (const int v : {0, 1, 3, 1}) cmap.Word(v);
    cmap.Wide(12); for (const int v : {4, 16 + segments * 8, 0, segments * 2, power * 2, log, (segments - power) * 2}) cmap.Word(v);
    for (const auto &r : ranges) cmap.Word(r[1]);
    cmap.Word(0); for (const auto &r : ranges) cmap.Word(r[0]);
    for (const auto &r : ranges) cmap.Word(r[2]);
    for (int i = 0; i < segments; ++i) cmap.Word(0);
    // The bitmaps. As GDI, a size without its own takes the next smaller.
    Writer &bits = table["EBDT"], &sizes = table["EBLC"], places;
    bits.Wide(0x20000);
    std::map<unsigned, std::pair<const Strike *, unsigned>> by_em;
    for (const auto &[points, strike] : strikes)
    {
        const unsigned start = unsigned(places.data.size());
        places.Word(0); places.Word(count - 1); places.Wide(8); // one range with all
        places.Word(1); places.Word(1); places.Wide(unsigned(bits.data.size()));
        const size_t base = bits.data.size();
        for (const unsigned code : codes)
        {
            places.Wide(unsigned(bits.data.size() - base));
            const Glyph &glyph = strike.glyphs.at(code);
            for (const int v : {int(strike.height), int(glyph.width), 0, int(strike.ascent), int(glyph.width)}) bits.Byte(v);
            for (const auto &row : glyph.rows)
                for (size_t x = 0; x < row.size(); x += 8)
                { int v = 0; for (size_t k = 0; k < 8 && x + k < row.size(); ++k) v |= row[x + k] << (7 - k); bits.Byte(v); }
        }
        places.Wide(unsigned(bits.data.size() - base));
        by_em[strike.em] = {&strike, start};
    }
    std::map<unsigned, std::pair<const Strike *, unsigned>> all = by_em;
    for (unsigned size = 6; size <= by_em.rbegin()->first; ++size)
        if (!all.count(size)) { auto next = by_em.upper_bound(size); if (next != by_em.begin()) --next; all[size] = next->second; }
    sizes.Wide(0x20000); sizes.Wide(unsigned(all.size()));
    const unsigned header = 8 + unsigned(all.size()) * 48, length = 8 + 8 + unsigned(count + 1) * 4;
    for (const auto &[size, use] : all)
    {
        const Strike &strike = *use.first;
        sizes.Wide(header + use.second); sizes.Wide(length); sizes.Wide(1); sizes.Wide(0);
        int most = 0; for (const unsigned code : codes) most = std::max(most, int(strike.glyphs.at(code).width));
        for (int way = 0; way < 2; ++way)
            for (const int v : {int(strike.ascent), -int(strike.height - strike.ascent), most, 1, 0, 0, 0, 0, int(strike.ascent), -int(strike.height - strike.ascent), 0, 0}) sizes.Byte(v);
        sizes.Word(0); sizes.Word(count - 1); for (const int v : {int(size), int(size), 1, 1}) sizes.Byte(v);
    }
    sizes.data += places.data;
    Writer out;
    const int tables = int(table.size()); power = 1; log = 0; while (power * 2 <= tables) power *= 2, ++log;
    out.Wide(0x10000); for (const int v : {tables, power * 16, log, (tables - power) * 16}) out.Word(v);
    size_t offset = 12 + size_t(tables) * 16;
    for (auto &[tag, part] : table)
    {
        const size_t size = part.data.size(); while (part.data.size() % 4) part.Byte(0);
        unsigned sum = 0;
        for (size_t i = 0; i < part.data.size(); i += 4) for (int k = 0; k < 4; ++k) sum += unsigned((unsigned char)part.data[i + size_t(k)]) << (24 - 8 * k);
        out.data += tag; out.Wide(sum); out.Wide(unsigned(offset)); out.Wide(unsigned(size)); offset += part.data.size();
    }
    for (const auto &[tag, part] : table) out.data += part.data;
    return out.data;
}
}

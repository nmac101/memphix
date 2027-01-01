// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The text font of MS-DOS for Linux terminals, as a BDF file: the 8x16
// characters of all code pages in C:\WINDOWS\COMMAND\EGA.CPI, or those of a VGA.
#include "../../yesterdesk-shared/screen/vga_font.h"
#include <cstdio>
#include <cstring>
#include <glib.h>
#include <map>
#include <string>
namespace LinuxDosFont
{
inline constexpr char Family[] = "YesterDesk DOS";
using Glyphs = std::map<unsigned, const unsigned char *>;
inline void Page(Glyphs &glyphs, unsigned page, const unsigned char *rows)
{
    // What a PC shows for the control characters.
    static const char *const low = "☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼";
    const char *at = low;
    for (unsigned i = 1; i < 32; ++i, at = g_utf8_next_char(at)) glyphs.emplace(g_utf8_get_char(at), rows + i * 16);
    glyphs.emplace(0x2302, rows + 127 * 16);
    const std::string name = "CP" + std::to_string(page);
    for (unsigned i = 32; i < 256; ++i)
    {
        if (i == 127) continue;
        const char one = char(i);
        if (gchar *text = g_convert(&one, 1, "UTF-8", name.c_str(), nullptr, nullptr, nullptr))
        { glyphs.emplace(g_utf8_get_char(text), rows + i * 16); g_free(text); }
    }
}
inline std::string Make(const std::string &cpi)
{
    Glyphs glyphs;
    const auto *data = reinterpret_cast<const unsigned char *>(cpi.data());
    const auto word = [&](size_t at) { return at + 2 <= cpi.size() ? unsigned(data[at] | data[at + 1] << 8) : 0u; };
    const auto wide = [&](size_t at) { return size_t(word(at)) | size_t(word(at + 2)) << 16; };
    if (cpi.size() > 25 && !memcmp(data, "\xff" "FONT   ", 8))
    {
        size_t entry = wide(19);
        const unsigned count = word(entry); entry += 2;
        for (unsigned i = 0; i < count && entry + 28 <= cpi.size(); ++i, entry = wide(entry + 2))
        {
            size_t at = wide(entry + 24);
            if (word(entry + 6) != 1 || word(at) != 1) continue; // a screen, no printer
            const unsigned sizes = word(at + 2); at += 6;
            for (unsigned size = 0; size < sizes && at + 6 <= cpi.size(); ++size)
            {
                const unsigned height = data[at], width = data[at + 1], characters = word(at + 4); at += 6;
                if (height == 16 && width == 8 && characters == 256 && at + 4096 <= cpi.size()) Page(glyphs, word(entry + 16), data + at);
                at += size_t(height) * ((width + 7) / 8) * characters;
            }
        }
    }
    Page(glyphs, 437, VgaFont);
    std::string text = std::string("STARTFONT 2.1\nFONT -yesterdesk-") + Family + "-medium-r-normal--16-120-96-96-c-80-iso10646-1\nSIZE 12 96 96\nFONTBOUNDINGBOX 8 16 0 -4\n"
        "STARTPROPERTIES 11\nFAMILY_NAME \"" + Family + "\"\nWEIGHT_NAME \"Medium\"\nSLANT \"R\"\nSPACING \"C\"\nPIXEL_SIZE 16\nPOINT_SIZE 120\nAVERAGE_WIDTH 80\n"
        "CHARSET_REGISTRY \"ISO10646\"\nCHARSET_ENCODING \"1\"\nFONT_ASCENT 12\nFONT_DESCENT 4\nENDPROPERTIES\nCHARS " + std::to_string(glyphs.size()) + "\n";
    for (const auto &[code, rows] : glyphs)
    {
        char line[128];
        snprintf(line, sizeof line, "STARTCHAR U+%04X\nENCODING %u\nSWIDTH 500 0\nDWIDTH 8 0\nBBX 8 16 0 -4\nBITMAP\n", code, code);
        text += line;
        for (int row = 0; row < 16; ++row) { snprintf(line, sizeof line, "%02X\n", rows[row]); text += line; }
        text += "ENDCHAR\n";
    }
    return text + "ENDFONT\n";
}
}

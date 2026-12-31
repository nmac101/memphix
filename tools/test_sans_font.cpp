// SPDX-License-Identifier: GPL-2.0-or-later
// The font of host_sans_font_linux.h shows the dots of the .FON it was made of:
//   c++ -std=c++20 tools/test_sans_font.cpp -o build/test-sans-font $(pkg-config --cflags --libs glib-2.0 freetype2)
//   build/test-sans-font [SSERIFE.FON]
#include "host_sans_font_linux.h"
#include <cstdio>
#include <ft2build.h>
#include FT_FREETYPE_H
namespace
{
int failed = 0, checks = 0;
void Check(bool good, const char *what) { ++checks; if (!good && ++failed < 20) std::fprintf(stderr, "FAIL: %s\n", what); }
// A .FON with two sizes, characters 32 to 127, their dots by chance.
std::string Example()
{
    std::string file(0x100, '\0');
    const auto put = [&](size_t at, unsigned v, int bytes = 2) { if (file.size() < at + size_t(bytes)) file.resize(at + size_t(bytes)); while (bytes--) file[at++] = char(v), v >>= 8; };
    put(0, 0x5a4d); put(0x3c, 0x40, 4); put(0x40, 0x454e); put(0x40 + 0x24, 0x40);
    put(0x80, 4); put(0x82, 0x8008); put(0x84, 2);
    unsigned random = 1;
    for (unsigned i = 0; i < 2; ++i)
    {
        const size_t font = (file.size() + 15) / 16 * 16;
        const unsigned height = i ? 20 : 13;
        put(0x8a + i * 12, unsigned(font >> 4)); put(font + 118 + 97 * 4, 0);
        put(font, 0x200); put(font + 68, i ? 12 : 8); put(font + 74, height - 3); put(font + 76, 2); put(font + 88, height);
        put(font + 95, 32, 1); put(font + 96, 127, 1); put(font + 97, 95, 1);
        for (unsigned c = 0; c < 96; ++c)
        {
            const unsigned width = 1 + c % 17; const size_t bits = file.size();
            put(font + 118 + c * 4, width); put(font + 120 + c * 4, unsigned(bits - font));
            for (unsigned b = 0; b < (width + 7) / 8 * height; ++b)
            { random = random * 1103515245 + 12345; const unsigned left = width - b / height * 8; put(bits + b, (random >> 16) & (left < 8 ? 0xff00 >> left : 0xff), 1); }
        }
    }
    return file;
}
}
int main(int argc, char **argv)
{
    std::string file = Example();
    if (argc > 1)
    {
        gchar *data = nullptr; gsize size = 0;
        if (!g_file_get_contents(argv[1], &data, &size, nullptr)) return 2;
        file.assign(data, size); g_free(data);
    }
    LinuxSansFont::Strikes strikes, none;
    LinuxSansFont::Read(strikes, file);
    Check(strikes.size() >= 2 && strikes.begin()->second.glyphs.size() > 90, "the sizes and characters are read");
    for (size_t cut = 0; cut < file.size(); cut += file.size() / 40 + 1) { LinuxSansFont::Strikes some; LinuxSansFont::Read(some, file.substr(0, cut)); LinuxSansFont::Make(some, true); }
    Check(LinuxSansFont::Make(none, false).empty(), "no bitmaps, no font");
    LinuxSansFont::Read(none, file, "Nobody");
    Check(none.empty(), "a font with another name is left out");
    // Letters that are all as wide make a font for terminals.
    LinuxSansFont::Strikes alike;
    for (auto &[code, glyph] : alike[9].glyphs = strikes.begin()->second.glyphs) { glyph.width = 8; for (auto &row : glyph.rows) row.resize(8); }
    alike[9].ascent = 10; alike[9].em = 11; alike[9].height = strikes.begin()->second.height;
    FT_Library library; FT_Init_FreeType(&library);
    {
        const std::string font = LinuxSansFont::Make(alike, false, "Fixedsys");
        FT_Face face;
        const bool opened = !FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte *>(font.data()), FT_Long(font.size()), 0, &face);
        Check(opened && !std::strcmp(face->family_name, "Fixedsys") && FT_IS_FIXED_WIDTH(face), "the name and the fixed width");
    }
    for (const bool bold : {false, true})
    {
        const std::string font = LinuxSansFont::Make(strikes, bold);
        FT_Face face;
        if (FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte *>(font.data()), FT_Long(font.size()), 0, &face)) { Check(false, "FreeType opens it"); continue; }
        Check(!std::strcmp(face->family_name, "MS Sans Serif") && bool(face->style_flags & FT_STYLE_FLAG_BOLD) == bold, "its name and weight");
        const auto same = [&](const LinuxSansFont::Strike &strike, int flags, bool outline) {
            for (const auto &[code, glyph] : strike.glyphs)
            {
                if (FT_Load_Char(face, code, flags) || !FT_Get_Char_Index(face, code)) { Check(false, "the character is there"); continue; }
                const FT_GlyphSlot slot = face->glyph;
                Check(slot->advance.x == FT_Pos(glyph.width + bold) * 64, "its width");
                bool equal = true;
                for (int y = 0; y < int(strike.height); ++y)
                    for (int x = 0; x < int(glyph.width + bold); ++x)
                    {
                        const bool want = (x < int(glyph.width) && glyph.rows[y][x]) || (bold && x && glyph.rows[y][x - 1]);
                        const int column = x - slot->bitmap_left, row = y - (int(strike.ascent) - slot->bitmap_top);
                        const bool have = column >= 0 && row >= 0 && column < int(slot->bitmap.width) && row < int(slot->bitmap.rows) &&
                                          slot->bitmap.buffer[row * slot->bitmap.pitch + column / 8] >> (7 - column % 8) & 1;
                        equal &= want == have;
                    }
                Check(equal, outline ? "the dots of its outline" : "its dots");
            }
        };
        const int mono = FT_LOAD_RENDER | FT_LOAD_TARGET_MONO;
        for (const auto &[points, strike] : strikes)
        {
            FT_Set_Pixel_Sizes(face, 0, strike.em);
            same(strike, mono, false);
        }
        // 8 points at 96 dpi are 10.67 dots, and still the bitmaps of 11.
        FT_Set_Char_Size(face, 0, 8 * 64, 96, 96);
        same(strikes.begin()->second, mono, false);
        FT_Set_Pixel_Sizes(face, 0, strikes.begin()->second.em);
        same(strikes.begin()->second, mono | FT_LOAD_NO_BITMAP, true);
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
    std::printf("sans font: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}

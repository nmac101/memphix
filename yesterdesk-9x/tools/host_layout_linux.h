// SPDX-License-Identifier: GPL-2.0-or-later
// The keyboard layout of Linux as a layout of Windows, so that a key types the
// same in programs of both. Neo98 has the tables of five layouts; this makes the
// table of any other from the keysyms of X11, as far as Windows-1252 has the
// characters. docs/DESKTOP-SESSION.md.
#pragma once
#include "../src/usb_keys.h"
#include "../src/win98_keyboard_layouts.h"
#include <functional>
#include <iterator>
#include <vector>
namespace LinuxLayout
{
// A keysym in Windows-1252 and whether it waits for a letter; 0 without one.
inline unsigned char Character(unsigned long symbol, bool &dead)
{
    static const struct { unsigned short symbol; unsigned char character; } deads[] = {
        {0xfe50, '`'}, {0xfe51, 0xb4}, {0xfe52, '^'}, {0xfe53, '~'}, {0xfe57, 0xa8}, {0xfe58, 0xb0}, {0xfe5b, 0xb8}}, others[] = {
        {0x20ac, 0x80}, {0x1a9, 0x8a}, {0x1ae, 0x8e}, {0x1b9, 0x9a}, {0x1be, 0x9e}, {0x13bc, 0x8c}, {0x13bd, 0x9c}, {0x13be, 0x9f},
        {0xaa9, 0x97}, {0xaaa, 0x96}, {0xaae, 0x85}, {0xac9, 0x99}, {0xad0, 0x91}, {0xad1, 0x92}, {0xad2, 0x93}, {0xad3, 0x94},
        {0xae6, 0x95}, {0xafd, 0x82}, {0xafe, 0x84}, {0xffac, ','}, {0xffae, '.'}};
    dead = false;
    if ((symbol >= 0x20 && symbol < 0x7f) || (symbol >= 0xa0 && symbol < 0x100)) return static_cast<unsigned char>(symbol);
    for (const auto &entry : deads) if (entry.symbol == symbol) { dead = true; return entry.character; }
    for (const auto &entry : others) if (entry.symbol == symbol) return entry.character;
    return 0;
}
inline bool alt_gr = false; // the right Alt key types characters
// `symbol` answers the keysym of a PC scan code at a level: plain, Shift, AltGr
// and both. False for a layout without Latin letters, which keeps the US table.
inline bool Make(unsigned language, const std::function<unsigned long(unsigned scan, unsigned level)> &symbol)
{
    using namespace Win98KeyboardTranslate;
    static std::vector<unsigned char> keys[4], characters[4], dead;
    static unsigned char caps[32];
    static std::vector<Compose> compose;
    static Shift states[10];
    static const unsigned masks[4] = {0, ModifierShift, ModifierControl | ModifierAlt, ModifierControl | ModifierAlt | ModifierShift};
    unsigned char at[128] = {};
    bool used[256] = {}, waits = false;
    std::vector<unsigned> usages;
    for (unsigned usage = 4; usage <= 0x38; ++usage) if ((usage <= 0x27 || usage >= 0x2d) && usage != 0x32) usages.push_back(usage);
    const auto scan = [](unsigned usage) { return UsbKeys::BuiltIn(usage, 0x409, true).scan; };
    const auto take = [&](unsigned usage, unsigned key) { if (at[usage] || used[key]) return; at[usage] = static_cast<unsigned char>(key); used[key] = true; };
    // A letter is the virtual key of its own, digits stay where they are, and
    // Windows has four keys for signs that are the same in every country. The
    // rest keep the key of the US layout, or get one that is left.
    unsigned letters = 0;
    for (const unsigned usage : usages)
    {
        const unsigned plain = Character(symbol(scan(usage), 0), waits);
        if (plain >= 'a' && plain <= 'z') { take(usage, plain - 32); ++letters; }
        else if (usage >= 0x1e && usage <= 0x27) take(usage, UsbKeys::BuiltIn(usage, 0x409, true).vk);
        else if (plain == ',') take(usage, 0xbc);
        else if (plain == '-') take(usage, 0xbd);
        else if (plain == '.') take(usage, 0xbe);
        else if (plain == '+' || plain == '=') take(usage, 0xbb);
    }
    if (letters < 20) return false;
    for (const unsigned usage : usages) take(usage, UsbKeys::BuiltIn(usage, 0x409, true).vk);
    for (const unsigned usage : usages)
        for (const unsigned key : {0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xc0, 0xdb, 0xdc, 0xdd, 0xde, 0xdf}) take(usage, key);
    at[0x32] = at[0x31]; at[0x64] = 0xe2;
    usages.push_back(0x64);

    for (auto &list : keys) list.clear();
    for (auto &list : characters) list.clear();
    dead.clear();
    for (unsigned char &byte : caps) byte = 0;
    for (const unsigned usage : usages)
        for (unsigned level = 0; level < 4; ++level)
        {
            const unsigned char character = Character(symbol(scan(usage), level), waits);
            if (!character) continue;
            keys[level].push_back(at[usage]); characters[level].push_back(character);
            if (waits) for (const unsigned byte : {unsigned(character), 0u, masks[level], 0u}) dead.push_back(static_cast<unsigned char>(byte));
            // Caps Lock is Shift for a letter.
            const unsigned char plain = level == 1 && !waits ? Character(symbol(scan(usage), 0), waits) : 0;
            if (((plain >= 'a' && plain <= 'z') || plain >= 0xe0) && character == plain - 32) caps[at[usage] >> 3] |= static_cast<unsigned char>(1 << (at[usage] & 7));
        }
    const auto shifted = static_cast<unsigned char>(keys[1].size());
    // The keypad, which has no Shift.
    if (const unsigned char point = Character(symbol(0x53, 1), waits)) { keys[0].push_back(0x6e); characters[0].push_back(point); }
    const auto count = [](const std::vector<unsigned char> &list) { return static_cast<unsigned char>(list.size()); };
    alt_gr = !keys[2].empty() || !keys[3].empty();
    unsigned total = 0;
    const auto add = [&](const unsigned char *key, const unsigned char *character, unsigned char entries, unsigned mask, unsigned result)
    { if (entries || !mask) states[total++] = {key, character, entries, static_cast<unsigned char>(mask), static_cast<unsigned char>(result)}; };
    add(keys[0].data(), characters[0].data(), count(keys[0]), 0, 0);
    add(keys[0].data(), characters[0].data(), count(keys[0]), 1, 0);
    add(keys[1].data(), characters[1].data(), shifted, 2, 1);
    add(keys[1].data(), characters[1].data(), shifted, 3, 1);
    add(Tables::EnglishKeysd6, Tables::EnglishCharsda, 4, 4, 2);
    add(Tables::EnglishKeysde, Tables::EnglishCharse0, 2, 6, 3);
    add(keys[2].data(), characters[2].data(), count(keys[2]), 5, 6);
    add(keys[3].data(), characters[3].data(), count(keys[3]), 7, 7);
    if (compose.empty())
    {
        compose.assign(std::begin(Tables::SpanishCompose), std::end(Tables::SpanishCompose));
        static const Compose more[] = {{0xb8, 'c', 0xe7}, {0xb8, 'C', 0xc7}, {0xb8, ' ', 0xb8}, {0xb0, 'a', 0xe5}, {0xb0, 'A', 0xc5}, {0xb0, ' ', 0xb0}};
        compose.insert(compose.end(), std::begin(more), std::end(more));
    }
    HostLayout() = {language & 65535, FlagCapsBitmap | 8 | FlagWideDeadKeys, static_cast<unsigned char>(total), states, caps,
                    dead.data(), static_cast<unsigned char>(dead.size() / 4), compose.data(), static_cast<unsigned char>(compose.size())};
    for (unsigned usage = 0; usage < 128; ++usage) UsbKeys::Host()[usage] = at[usage];
    return true;
}
// Back to the tables of Neo98.
inline void Clear(unsigned language)
{
    Win98KeyboardTranslate::HostLayout() = {};
    for (unsigned usage = 0; usage < 128; ++usage) UsbKeys::Host()[usage] = 0;
    alt_gr = (language & 65535) != 0x409;
}
} // namespace LinuxLayout

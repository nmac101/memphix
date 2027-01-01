// SPDX-License-Identifier: GPL-2.0-or-later
// The Portuguese keyboard as a layout of Windows (tools/host_layout_linux.h).
//     python3 tools/test_linux_folder.py
#include "host_layout_linux.h"
#undef NDEBUG
#include <array>
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
using namespace Win98KeyboardTranslate;
static std::string Type(std::initializer_list<unsigned> usages, unsigned mask = 0, bool caps = false)
{
    std::string text;
    Pending pending;
    unsigned char state[256] = {}, out[2];
    if (mask & 1) state[0x12] = 0x80;
    if (mask & 2) state[0x10] = 0x80;
    if (mask & 4) state[0x11] = 0x80;
    state[0x14] = caps;
    for (const unsigned usage : usages)
    {
        const auto key = UsbKeys::Map(usage, 0x816, true);
        const int count = ToAscii(*FindLayout(0x816), pending, key.vk, key.scan, state, 0, out);
        for (int i = 0; i < count; ++i) text += char(out[i]);
    }
    return text;
}
int main(int, char **)
{
    assert(!FindLayout(0x816) && UsbKeys::Map(0x33, 0x409, true).vk == 0xba);
    // US letters and digits, and what differs in Portugal: scan code, four levels.
    std::map<unsigned, std::array<unsigned long, 4>> keys{
        {0x0c, {'\'', '?', 0, 0}}, {0x0d, {0xab, 0xbb, 0xfe5b, 0}}, {0x1a, {'+', '*', 0xfe57, 0}}, {0x1b, {0xfe51, 0xfe50, 0, 0}}, {0x27, {0xe7, 0xc7, 0, 0}},
        {0x28, {0xba, 0xaa, 0xfe52, 0}}, {0x2b, {0xfe53, 0xfe52, 0, 0}}, {0x29, {'\\', '|', 0, 0}}, {0x33, {',', ';', 0, 0}}, {0x34, {'.', ':', 0, 0}},
        {0x35, {'-', '_', 0, 0}}, {0x56, {'<', '>', 0, 0}}};
    for (unsigned usage = 4; usage <= 0x27; ++usage)
    {
        const auto key = UsbKeys::BuiltIn(usage, 0x409, true);
        keys[key.scan] = usage <= 0x1d ? std::array<unsigned long, 4>{key.vk + 32, key.vk, 0, 0} : std::array<unsigned long, 4>{key.vk, '!', 0, 0};
    }
    keys[0x03][2] = '@'; keys[0x12][2] = 0x20ac;
    const auto symbol = [&](unsigned scan, unsigned level) { const auto at = keys.find(scan); return at == keys.end() ? 0 : at->second[level]; };
    assert(LinuxLayout::Make(0x816, symbol) && LinuxLayout::alt_gr);
    assert(Type({0x33}) == "\xe7" && Type({0x33}, 2) == "\xc7" && Type({0x33}, 0, true) == "\xc7");
    assert(Type({0x30, 4}) == "\xe1" && Type({0x31, 4}) == "\xe3" && Type({0x30, 0x2c}) == "\xb4");
    assert(Type({0x1f}, 5) == "@" && Type({8}, 5) == "\x80" && Type({0x2d}) == "'" && Type({0x64}) == "<");
    assert(Type({4}, 0, true) == "A" && Type({0x36}, 0, true) == ",");
    // Every key has one of its own, and letters keep theirs.
    std::map<unsigned, unsigned> seen;
    for (unsigned usage = 4; usage <= 0x38; ++usage)
        if ((usage <= 0x27 || usage >= 0x2d) && usage != 0x32) assert(!seen.count(UsbKeys::Map(usage, 0x816, true).vk) && (seen[UsbKeys::Map(usage, 0x816, true).vk] = 1));
    assert(UsbKeys::Map(4, 0x816, true).vk == 'A' && UsbKeys::Map(0x36, 0x816, true).vk == 0xbc && UsbKeys::Map(0x63, 0x816, true).vk == 0x6e);
    // Without Latin letters there is nothing to make, and Neo98's own come back.
    assert(!LinuxLayout::Make(0x419, [](unsigned, unsigned) { return 0x6c1ul; }));
    LinuxLayout::Clear(0x409);
    assert(!FindLayout(0x816) && !LinuxLayout::alt_gr && UsbKeys::Map(0x33, 0x409, true).vk == 0xba);
    puts("Linux layout: ok");
}

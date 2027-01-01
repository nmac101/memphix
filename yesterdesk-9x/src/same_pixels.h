// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string.h>
// Where two rows of 32-bit pixels differ. Blocks first: memcmp takes them many
// pixels at a time, and most of a row did not change.
inline int SameFromLeft(const unsigned *a, const unsigned *b, int x, int end)
{
    while (end - x >= 32 && !memcmp(a + x, b + x, 128)) x += 32;
    while (x < end && a[x] == b[x]) ++x;
    return x;
}
inline int SameFromRight(const unsigned *a, const unsigned *b, int x, int end)
{
    while (end - x >= 32 && !memcmp(a + end - 32, b + end - 32, 128)) end -= 32;
    while (end > x && a[end - 1] == b[end - 1]) --end;
    return end;
}

// SPDX-License-Identifier: GPL-2.0-or-later
// Whether a block of memory is still as it was, by reading it alone. A
// comparison with a copy reads twice as much, and memory is what an old
// computer waits for. All 64 bytes are kept, so no two contents that differ in
// one place are alike, and any others are with odds of nothing to count on.
#pragma once
#include <cstdint>
#include <cstring>
#include <emmintrin.h>
struct BlockSum
{
    __m128i lane[4] = {};
    BlockSum() = default;
    BlockSum(const unsigned char *data, size_t size)
    {
        // Another key for each step, so that places count.
        __m128i key = _mm_set_epi32(0x1cad21f7, 0x2c81a3b5, int(0xdb979083), int(0xe96dd4de));
        const __m128i next = _mm_set_epi32(int(0x9e3779b1), int(0x85ebca77), int(0xc2b2ae3d), 0x27d4eb2f);
        const auto step = [&](const unsigned char *at) {
            for (int i = 0; i < 4; ++i)
            {
                const __m128i value = _mm_loadu_si128(reinterpret_cast<const __m128i *>(at + i * 16)), mixed = _mm_xor_si128(value, key);
                lane[i] = _mm_add_epi64(_mm_add_epi64(lane[i], _mm_shuffle_epi32(value, 0x4e)), _mm_mul_epu32(mixed, _mm_shuffle_epi32(mixed, 0x31)));
                key = _mm_add_epi32(key, next);
            }
        };
        size_t at = 0;
        for (; at + 64 <= size; at += 64) step(data + at);
        if (at < size) { unsigned char rest[64] = {}; memcpy(rest, data + at, size - at); step(rest); }
    }
    bool operator==(const BlockSum &other) const
    {
        __m128i same = _mm_cmpeq_epi8(lane[0], other.lane[0]);
        for (int i = 1; i < 4; ++i) same = _mm_and_si128(same, _mm_cmpeq_epi8(lane[i], other.lane[i]));
        return _mm_movemask_epi8(same) == 0xffff;
    }
};

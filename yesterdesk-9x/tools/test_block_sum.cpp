// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_block_sum.h"
#include <chrono>
#include <cstdio>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main()
{
    std::vector<unsigned char> block(4096 + 1), copy;
    unsigned random = 7;
    const auto any = [&] { return (random = random * 1103515245 + 12345) >> 16; };
    for (int kind = 0; kind < 3; ++kind)   // nothing, floats that repeat, anything
    {
        for (size_t i = 0; i < block.size(); ++i) block[i] = kind == 0 ? 0 : kind == 1 ? (unsigned char)("\0\0\x80\x3f"[i & 3]) : (unsigned char)any();
        for (const size_t size : {size_t(4096), size_t(100), size_t(64), size_t(1), size_t(4095)})
        {
            const BlockSum before(&block[1], size);
            CHECK(before == BlockSum(&(copy = block)[1], size));
            for (int i = 0; i < 20000; ++i)
            {
                // One bit; two words that change places; a word that goes up while another goes down.
                copy = block;
                const size_t a = 1 + any() % size, b = 1 + any() % size;
                if (i % 3 == 0) copy[a] ^= (unsigned char)(1u << any() % 8);
                else if (i % 3 == 1) std::swap(copy[a], copy[b]);
                else ++copy[a], --copy[b];
                CHECK((BlockSum(&copy[1], size) == before) == !memcmp(&copy[1], &block[1], size));
            }
        }
    }
    std::vector<unsigned char> large(64u << 20), other = large;
    for (size_t i = 0; i < large.size(); ++i) other[i] = large[i] = (unsigned char)i;
    const auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    unsigned same = 0;
    double t = now(); for (size_t i = 0; i < large.size(); i += 4096) same += !memcmp(&large[i], &other[i], 4096);
    const double compared = now() - t;
    t = now(); BlockSum all; for (size_t i = 0; i < large.size(); i += 4096) same += BlockSum(&large[i], 4096) == all;
    printf("BLOCK SUM PASS: %.0f MB/s, a comparison %.0f MB/s (%u)\n", 64 / (now() - t), 64 / compared, same);
}

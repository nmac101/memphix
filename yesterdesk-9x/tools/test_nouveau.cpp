// SPDX-License-Identifier: GPL-2.0-or-later
// Requests of the nouveau driver that wait for each other: every piece arrives
// once, in order and with its buffers, before anything that waits for the card.
#include "host_nouveau.h"
#include <cstdio>
using namespace Nouveau;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static std::vector<uint64_t> arrived;   // offset of each piece, and its buffer's handle above
static unsigned calls, closed, made, most_buffers = 1000, wrong;
static int WriteRead(int, unsigned long command, void *data, unsigned long)
{
    if (command == NewBuffer) { static_cast<New *>(data)->handle = 500 + made++; return 0; }
    if (command != Push) return 0;
    auto &r = *static_cast<Request *>(data);
    ++calls;
    r.vram = 1000, r.gart = 2000;
    if (r.buffers > most_buffers) return -12;
    auto *b = reinterpret_cast<const Buffer *>(uintptr_t(r.buffer));
    auto *p = reinterpret_cast<const Piece *>(uintptr_t(r.piece));
    for (unsigned i = 0; i < r.buffers; ++i)
        for (unsigned j = 0; j < i; ++j) wrong += b[i].handle == b[j].handle;   // the kernel turns that down
    for (unsigned i = 0; i < r.buffers; ++i) wrong += !b[i].valid;
    for (unsigned i = 0; i < r.pieces; ++i)
    {
        if (p[i].buffer >= r.buffers) { ++wrong; continue; }
        arrived.push_back(p[i].offset | uint64_t(b[p[i].buffer].handle) << 32);
    }
    return 0;
}
static int Write(int, unsigned long, void *, unsigned long) { return 0; }
static int Close(int, uint32_t) { ++closed; return 0; }
int main()
{
    Requests requests({WriteRead, Write, Close});
    std::vector<uint64_t> sent;
    unsigned random = 1, number = 0;
    const auto any = [&](unsigned n) { return (random = random * 1103515245 + 12345) >> 16 & 0x7fff ? (random >> 16) % n : 0; };
    const auto ask = [&](uint32_t channel, unsigned memory = 6) {
        Buffer b[6] = {};
        Piece p[3] = {};
        const unsigned buffers = 1 + any(6), pieces = 1 + any(3), first = 1 + any(40);
        for (unsigned i = 0; i < buffers; ++i) b[i] = {0, first + i * 3, 2, i & 1 ? 2u : 0u, memory, 1, 0, 0};
        for (unsigned i = 0; i < pieces; ++i) { p[i] = {any(buffers), 0, ++number, 8}; sent.push_back(p[i].offset | uint64_t(b[p[i].buffer].handle) << 32); }
        Request r = {channel, buffers, uint64_t(uintptr_t(b)), 0, pieces, 0, uint64_t(uintptr_t(p)), {}, 0, 0};
        const int result = requests.WriteRead(3, Push, &r, sizeof r);
        memset(b, 0xee, sizeof b), memset(p, 0xee, sizeof p);   // they are the driver's again
        return !result && r.vram == 1000 && r.gart == 2000;
    };
    requests.on = true;
    for (unsigned limit : {1000u, 12u})
    {
        most_buffers = limit;
        for (unsigned i = 0; i < 20000; ++i)
        {
            const Gather wait;
            CHECK(ask(any(50) ? 1 : 2, any(30) ? 6 : any(2) ? 2 : 4));
            uint32_t handle = 7;
            if (!any(40)) { requests.Write(3, 0x42, &handle, 4); CHECK(arrived == sent); }
            if (!any(60)) { requests.WriteRead(3, 0, &handle, 4); CHECK(arrived == sent); }
            if (!any(60)) { requests.Submit(); CHECK(arrived == sent); }
            if (!any(60)) { requests.Close(3, uint32_t(arrived.back() >> 32)); }
            if (!any(60)) { Requests::gather = false; CHECK(ask(1)); CHECK(arrived == sent); }
        }
        requests.Submit();
        CHECK(arrived == sent && !wrong);
        if (limit == 1000) { printf("%u requests in %u\n", 20000, calls); CHECK(calls < 4000); }
    }
    // A buffer that still waits is not closed before it is asked for.
    { const Gather wait; for (int i = 0; i < 3; ++i) CHECK(ask(1)); const auto last = uint32_t(sent.back() >> 32); requests.Close(3, last); CHECK(arrived == sent); }
    // A fence's page is used again; another buffer is not, nor one of another card.
    New page = {}; page.size = 4096; page.domain = 4;
    New one = page, two = page, other = page, large = page;
    large.size = 8192;
    requests.WriteRead(3, NewBuffer, &one, sizeof one);
    const unsigned before = closed;
    CHECK(!requests.Close(3, one.handle) && closed == before);
    requests.WriteRead(4, NewBuffer, &other, sizeof other);
    CHECK(other.handle != one.handle);
    requests.WriteRead(3, NewBuffer, &two, sizeof two);
    CHECK(two.handle == one.handle);
    requests.WriteRead(3, NewBuffer, &large, sizeof large);
    CHECK(large.handle != one.handle && !requests.Close(3, large.handle) && closed == before + 1);
    puts("NOUVEAU PASS: 40000 requests, each piece once and in order");
}

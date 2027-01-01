// SPDX-License-Identifier: GPL-2.0-or-later
// Work arrives whole and in order through a ring that wraps many times, and Wait is a promise.
#include "host_work_queue.h"
#include <cstdio>
#include <cstring>
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main()
{
    WorkQueue &queue = *new WorkQueue;
    unsigned long long sum = 0, expected = 0;   // the worker's until Wait
    unsigned order = 0, random = 1;
    bool right = true;
    for (unsigned i = 0; i < 60000; ++i)
    {
        random = random * 1103515245 + 12345;
        const size_t bytes = random >> 16 & 1 ? 0 : i % 977 ? random >> 20 : WorkQueue::Most;
        auto *room = queue.Room(bytes);
        CHECK(room);
        memset(room, int(i & 255), bytes);
        queue.Post([&, room, bytes, i] {
            right &= order++ == i && (!bytes || (room[0] == (i & 255) && !memcmp(room, room + 1, bytes - 1)));
            sum += i;
        });
        expected += i;
        if (i % 1000 == 0) { queue.Wait(); CHECK(sum == expected && right); }
        if (i % 777 == 0) queue.Kick();
    }
    queue.Wait();
    CHECK(sum == expected && right && order == 60000);
    CHECK(!queue.Room(WorkQueue::Most + 1));
    unsigned long long half = 0;
    int done = 0;
    for (int i = 0; i < 4; ++i) { queue.Post([&] { ++done; }); if (i == 1) half = queue.Posted(); }
    queue.Wait(half);
    queue.Wait();
    CHECK(done == 4);
    puts("WORK QUEUE PASS: 60000 pieces in order, 4 MB ring");
}

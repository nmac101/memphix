// SPDX-License-Identifier: GPL-2.0-or-later
// Work of one thread, done in order by a second one. The bytes a piece of work
// needs travel with it, in one ring that both share.
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <csignal>
#include <cstddef>
#include <memory>
#include <mutex>
#include <new>
#include <pthread.h>
#include <thread>
#include <type_traits>
#include <utility>
class WorkQueue
{
    struct Record { void (*run)(void *); size_t work, size; };   // no work: the rest of the ring
    static constexpr size_t Ring = 4u << 20, Align = 64, Unheard = 32u << 10;
    static size_t Up(size_t n) { return (n + Align - 1) & ~(Align - 1); }
    std::unique_ptr<unsigned char[]> ring;
    unsigned char *base = nullptr;
    // Bytes since the start: posted, done, and the ones somebody waits for.
    std::atomic<unsigned long long> posted{0}, done{0}, wanted{~0ull};
    std::atomic<bool> asleep{false};
    unsigned long long told = 0;
    size_t room = 0;
    std::mutex lock;
    std::condition_variable work, progress;
    unsigned char *At(unsigned long long position) const { return base + position % Ring; }
    void Work()
    {
        for (unsigned long long at = 0;;)
        {
            if (at == posted)
            {
                std::unique_lock<std::mutex> hold(lock);
                asleep = true;
                work.wait(hold, [&] { return at != posted; });
                asleep = false;
            }
            auto &record = *reinterpret_cast<Record *>(At(at));
            const size_t size = record.size;
            if (record.run) record.run(At(at) + record.work);
            done = at += size;
            if (at >= wanted) { std::lock_guard<std::mutex> hold(lock); progress.notify_one(); }
        }
    }
    // Waits until the ring may be written up to `end`. A full ring is
    // waited for until a quarter of it is free, not once for every piece.
    void Free(unsigned long long end)
    {
        if (end > Ring && done < end - Ring) Wait(std::min<unsigned long long>(posted, end - Ring + Ring / 4));
    }
    // The next `size` bytes in one piece, once the worker is through with them.
    unsigned char *Reserve(size_t size)
    {
        const size_t left = Ring - posted % Ring;
        if (left < size)
        {
            Free(posted + left);
            new (At(posted)) Record{nullptr, 0, left};
            posted = posted + left;
        }
        Free(posted + size);
        return At(posted);
    }

  public:
    static constexpr size_t Most = 768u << 10;   // bytes of one piece of work
    static constexpr size_t Head = Align;
    WorkQueue() : ring(new unsigned char[Ring + Align])
    {
        base = reinterpret_cast<unsigned char *>(Up(reinterpret_cast<size_t>(ring.get())));
        // Signals are for the threads that know what to do with them.
        sigset_t all, before;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &before);
        std::thread([this] { Work(); }).detach();   // sleeps to the end of the process
        pthread_sigmask(SIG_SETMASK, &before, nullptr);
    }
    // Room for the bytes of the next Post, none when they are too many.
    unsigned char *Room(size_t bytes)
    {
        room = 0;
        if (bytes > Most) return nullptr;
        room = Up(bytes);
        return Reserve(Head + room + Align * 32) + Head;
    }
    template <class Task> void Post(Task task)
    {
        static_assert(sizeof(Task) <= Align * 32 && alignof(Task) <= Align);
        static_assert(sizeof(Record) <= Head);
        const size_t size = Head + room + Up(sizeof(Task));
        unsigned char *at = Reserve(Head + room + Align * 32);
        new (at + Head + room) Task(std::move(task));
        new (at) Record{[](void *p) { auto &t = *static_cast<Task *>(p); t(); t.~Task(); }, Head + room, size};
        room = 0;
        posted = posted + size;
        // A worker that sleeps is woken for a good piece of work at a time:
        // nobody sees the results before Kick or Wait.
        if (posted - told >= Unheard) Kick();
    }
    void Kick()
    {
        told = posted;
        if (!asleep) return;
        { std::lock_guard<std::mutex> hold(lock); }
        work.notify_one();
    }
    unsigned long long Posted() const { return posted; }
    void Wait(unsigned long long until)
    {
        if (done >= until) return;
        Kick();
        std::unique_lock<std::mutex> hold(lock);
        wanted = until;
        progress.wait(hold, [&] { return done >= until; });
        wanted = ~0ull;
    }
    void Wait() { Wait(posted); }
};

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// NEO98 owns cooperative host execution contexts. The host supplies the scheduler.
// This preserves a native Windows-service call stack while an API waits for input.
class Fiber
{
  public:
    using Entry = void (*)(void *);
    Fiber() = default;
    ~Fiber();
    Fiber(const Fiber &) = delete;
    Fiber &operator=(const Fiber &) = delete;
    // Window procedures stand in each other on this stack
    // (Application::EnterCallback). The system gives the pages as they are
    // touched. The frames of AddressSanitizer are several times larger.
#if defined(__SANITIZE_ADDRESS__)
#define NEO98_FIBER_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NEO98_FIBER_ASAN 1
#endif
#endif
#ifdef NEO98_FIBER_ASAN
    static constexpr unsigned DefaultStack = 16 * 1024 * 1024;
#else
    static constexpr unsigned DefaultStack = 4 * 1024 * 1024;
#endif
    bool Start(Entry, void *, unsigned stack_bytes = DefaultStack);
    void Resume();
    void Yield();
    bool Finished() const
    {
        return finished;
    }
    bool Active() const
    {
        return active;
    }
    void Run();
    const unsigned char *StackBase() const { return stack; }
    unsigned StackBytes() const { return size; }
    // Whether the entry has begun to run.
    bool Started() const
    {
        return started;
    }

  private:
    struct alignas(16) Context
    {
        unsigned long long words[24] = {};
    } caller, callee;
    Entry entry = nullptr;
    void *argument = nullptr;
    unsigned char *stack = nullptr;
    unsigned size = 0;
    bool finished = false, active = false, started = false;
    void *caller_fake = nullptr, *callee_fake = nullptr;
    const void *caller_bottom = nullptr;
    __SIZE_TYPE__ caller_size = 0;
};

// SPDX-License-Identifier: GPL-2.0-or-later
// Static thread-local storage from PE directory 9. Assign indexes when modules
// load, allocate each thread's blocks, copy initial data, and release the blocks
// when the thread exits.
#include "x86_app.h"
#include <stdio.h>
namespace X86
{
// IMAGE_TLS_DIRECTORY32 fields at +0, +4, +8, +0Ch, +10h, +14h. Win98 reads
// StartAddressOfRawData, EndAddressOfRawData, AddressOfIndex and SizeOfZeroFill
// and never touches AddressOfCallBacks, Characteristics or the directory size.
// The four addresses are virtual addresses and carry base relocations, so they
// are already correct for the loaded image.
bool Application::RegisterStaticTls(unsigned module)
{
    auto &m = modules[module];
    if (!m.pe || !m.pe->HasTls())
        return true;
    if (static_tls_count == 32)
    {
        Fail("More static TLS modules than the loader supports");
        return false;
    }
    const unsigned directory = m.pe->TlsDirectory();
    const unsigned start = Read32(directory), end = Read32(directory + 4);
    const unsigned index_address = Read32(directory + 8), zero_fill = Read32(directory + 16);
    if (state == Failed)
        return false;
    // The original computes (End - Start) + SizeOfZeroFill without any check
    // and passes it to the heap. Its heap refuses more than 0FFFFF98h bytes;
    // a reversed or absurd template therefore fails there, not here.
    const unsigned raw_size = end - start;
    if (end < start || raw_size > 0x0fffff98 || zero_fill > 0x0fffff98 - raw_size)
    {
        Fail("Static TLS template exceeds the Win98 heap limit");
        return false;
    }
    const unsigned index = AllocateTlsSlot();
    if (index == ~0u)
    {
        // an exhausted slot pool tears the process down. The 80
        // slots are shared with TlsAlloc.
        Fail("No free TLS slot for a static TLS module");
        return false;
    }
    auto &record = static_tls[static_tls_count++];
    record.module = module;
    record.index = index;
    record.raw = start;
    record.raw_size = raw_size;
    record.zero_fill = zero_fill;
    record.index_address = index_address;
    // publishes the index into the module's own data before any of its
    // code runs. The.data page is writable, but the loader flag keeps this
    // independent of the section attributes the file asks for.
    ++loader_writes;
    Write32(index_address, index);
    --loader_writes;
    if (log)
    {
        char message[320];
        snprintf(message, sizeof message, "Static TLS module %s index=%u raw=%u zero=%u",
                 m.path[0] ? m.path : "process image", index, raw_size, zero_fill);
        log(message);
    }
    return state != Failed;
}
// Runs once, after the static import graph is bound and before any guest code.
// Windows 98 walks the process module list from its head; the EXE is its first
// entry, so the EXE takes the first index.
bool Application::InitializeStaticTls()
{
    if (!RegisterStaticTls(0))
        return false;
    // Nothing is unloaded while the import graph is bound, so the slot numbers
    // in modules are the load order.
    for (unsigned i = 1; i < module_watermark; ++i)
        if (modules[i].kind == 3 && !RegisterStaticTls(i))
            return false;
    return static_tls_count == 0 || StartThreadStaticTls(0);
}
// One process heap block per module and thread: zero filled by the
// allocator, then the template copied over its front.
bool Application::StartThreadStaticTls(unsigned thread)
{
    auto &t = threads[thread];
    const unsigned teb = TebOf(thread);
    for (unsigned i = 0; i < static_tls_count; ++i)
    {
        const auto &record = static_tls[i];
        const unsigned block = ProcessHeapBlock(record.raw_size + record.zero_fill);
        if (!block)
        {
            // Windows 98 answers a message box and fails the caller. A thread
            // without its blocks cannot run guest code at all.
            EndThreadStaticTls(thread);
            last_error = 8;
            return false;
        }
        t.static_tls_blocks[i] = block;
        unsigned char buffer[1024];
        for (unsigned done = 0; done < record.raw_size;)
        {
            const unsigned rest = record.raw_size - done;
            const unsigned count = rest < sizeof buffer ? rest : (unsigned)sizeof buffer;
            if (!Read(record.raw + done, buffer, count) || !Store(block + done, buffer, count))
                return false;
            done += count;
        }
        Write32(teb + 0x88 + record.index * 4, block);
        if (state == Failed)
            return false;
    }
    return true;
}
// called after the module's DLL_THREAD_DETACH.
void Application::EndThreadStaticTls(unsigned thread)
{
    auto &t = threads[thread];
    const unsigned teb = TebOf(thread);
    for (unsigned i = 0; i < static_tls_count; ++i)
    {
        if (!t.static_tls_blocks[i])
            continue;
        FreeProcessHeapBlock(t.static_tls_blocks[i]);
        t.static_tls_blocks[i] = 0;
        if (cpu && state != Failed)
            Write32(teb + 0x88 + static_tls[i].index * 4, 0);
    }
}
} // namespace X86

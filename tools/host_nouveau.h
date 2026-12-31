// SPDX-License-Identifier: GPL-2.0-or-later
// What Mesa's driver for NVIDIA cards (nouveau) asks the kernel for, in fewer
// requests. It hands over every draw by itself, which takes longer than the
// rest of the draw, and has a new page mapped for each hand-over, for which
// the card has to stop. Several draws go in one request here, and the pages
// are used again. The program's own drmCommandWriteRead and its like come
// before those of libdrm for the driver too.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>
namespace Nouveau
{
// As in the kernel's nouveau_drm.h.
enum Command : unsigned long { NewBuffer = 0x40, Push = 0x41 };
struct Buffer { uint64_t user; uint32_t handle, read, write, valid; uint32_t presumed, domain; uint64_t offset; };
struct Piece { uint32_t buffer, pad; uint64_t offset, length; };
struct Request { uint32_t channel, buffers; uint64_t buffer; uint32_t relocations, pieces; uint64_t relocation, piece; uint32_t suffix[2]; uint64_t vram, gart; };
struct New { uint32_t handle, domain; uint64_t size, offset, map; uint32_t tile_mode, tile_flags, hint, align; };
static_assert(sizeof(Buffer) == 40 && sizeof(Piece) == 24 && sizeof(Request) == 64 && sizeof(New) == 48);

struct Kernel
{
    int (*write_read)(int, unsigned long, void *, unsigned long);
    int (*write)(int, unsigned long, void *, unsigned long);
    int (*close)(int, uint32_t);
};
class Requests
{
    static constexpr unsigned Most = 32, MostPieces = 256, MostBuffers = 512, Pages = 64;
    const Kernel kernel;
    std::mutex lock;
    // What waits, as it was asked for and as one.
    std::vector<Request> waiting;
    std::vector<Buffer> buffers, joined;
    std::vector<Piece> pieces, joined_pieces;
    std::vector<uint32_t> place;   // of a handle in `joined`, from 1
    int fd = -1;
    // The channel a full answer is known from: which memory there is.
    int known_fd = -1;
    uint32_t known_channel = 0;
    uint64_t vram = 0, gart = 0;
    struct { int fd; New buffer; bool used; } pages[Pages];
    unsigned page_count = 0;

    int Pass(int at, Request &r)
    {
        const int result = kernel.write_read(at, Push, &r, sizeof r);
        if (!result) known_fd = at, known_channel = r.channel, vram = r.vram, gart = r.gart;
        return result;
    }
    static uint64_t Address(const void *p) { return uint64_t(uintptr_t(p)); }
    int Send()
    {
        if (waiting.empty()) return 0;
        Request all = waiting.back();
        all.buffers = uint32_t(joined.size()), all.buffer = Address(joined.data());
        all.pieces = uint32_t(joined_pieces.size()), all.piece = Address(joined_pieces.data());
        int result = Pass(fd, all);
        if (result && waiting.size() > 1)
        {
            // Too much memory at once, for one: each as it was meant.
            result = 0;
            size_t buffer = 0, piece = 0;
            for (Request &one : waiting)
            {
                one.buffer = Address(buffers.data() + buffer), one.piece = Address(pieces.data() + piece);
                buffer += one.buffers, piece += one.pieces;
                if (const int failed = Pass(fd, one)) result = failed;
            }
        }
        for (const Buffer &b : joined) place[b.handle] = 0;
        waiting.clear(), buffers.clear(), joined.clear(), pieces.clear(), joined_pieces.clear();
        return result;
    }
    void Add(int at, const Request &r)
    {
        const auto *b = reinterpret_cast<const Buffer *>(uintptr_t(r.buffer));
        const auto *p = reinterpret_cast<const Piece *>(uintptr_t(r.piece));
        for (unsigned i = 0; i < r.buffers; ++i)
        {
            if (b[i].handle >= place.size()) place.resize(b[i].handle + 256);
            // In one memory for one and in the other for another.
            if (const uint32_t there = place[b[i].handle]; there && !(joined[there - 1].valid & b[i].valid)) { Send(); break; }
        }
        fd = at;
        waiting.push_back(r);
        buffers.insert(buffers.end(), b, b + r.buffers);
        pieces.insert(pieces.end(), p, p + r.pieces);
        for (unsigned i = 0; i < r.buffers; ++i)
        {
            auto &there = place[b[i].handle];
            if (!there) { joined.push_back(b[i]); there = uint32_t(joined.size()); continue; }
            auto &one = joined[there - 1];
            one.read |= b[i].read, one.write |= b[i].write, one.valid &= b[i].valid;
        }
        for (unsigned i = 0; i < r.pieces; ++i)
        {
            joined_pieces.push_back(p[i]);
            joined_pieces.back().buffer = place[b[p[i].buffer].handle] - 1;
        }
    }

  public:
    bool on = false;                          // the card is one of nouveau's
    static inline thread_local bool gather = false;   // nobody else waits for what this thread asks for
    explicit Requests(const Kernel &k) : kernel(k) {}
    void Submit() { std::lock_guard<std::mutex> hold(lock); Send(); }
    int WriteRead(int at, unsigned long command, void *data, unsigned long size)
    {
        if (!on) return kernel.write_read(at, command, data, size);
        std::lock_guard<std::mutex> hold(lock);
        if (command == NewBuffer && size == sizeof(New))
        {
            // Only the driver's fences are a page that the processor never sees.
            auto &wanted = *static_cast<New *>(data);
            const bool page = wanted.size == 4096 && wanted.domain == 4 && !wanted.tile_mode;
            for (unsigned i = 0; page && i < page_count; ++i)
                if (!pages[i].used && pages[i].fd == at) { pages[i].used = true; wanted = pages[i].buffer; return 0; }
            const int result = kernel.write_read(at, command, data, size);
            if (page && !result && page_count < Pages) pages[page_count++] = {at, wanted, true};
            return result;
        }
        if (command != Push || size != sizeof(Request)) { Send(); return kernel.write_read(at, command, data, size); }
        auto &r = *static_cast<Request *>(data);
        const bool plain = r.pieces && !r.relocations && !(r.vram & 1) && r.pieces <= MostPieces && r.buffers <= MostBuffers &&
                           known_fd == at && known_channel == r.channel;
        if (!waiting.empty() && (!plain || fd != at || waiting.back().channel != r.channel ||
                                 joined.size() + r.buffers > MostBuffers || joined_pieces.size() + r.pieces > MostPieces)) Send();
        if (!plain || (!gather && waiting.empty())) return Pass(at, r);
        Add(at, r);
        const int result = !gather || waiting.size() >= Most ? Send() : 0;
        r.vram = vram, r.gart = gart;
        return result;
    }
    int Write(int at, unsigned long command, void *data, unsigned long size)
    {
        if (on) Submit();   // it may wait for the card
        return kernel.write(at, command, data, size);
    }
    int Close(int at, uint32_t handle)
    {
        if (on)
        {
            std::lock_guard<std::mutex> hold(lock);
            for (unsigned i = 0; i < page_count; ++i)
                if (pages[i].fd == at && pages[i].buffer.handle == handle) { pages[i].used = false; return 0; }
            if (handle < place.size() && place[handle]) Send();
        }
        return kernel.close(at, handle);
    }
};
Requests &Asked();
// While one lives, what this thread draws may wait for more.
struct Gather
{
    bool before = Requests::gather;
    explicit Gather(bool wait = true) { Requests::gather = wait; if (!wait) Asked().Submit(); }
    ~Gather() { Requests::gather = before; }
    Gather(const Gather &) = delete;
};
}

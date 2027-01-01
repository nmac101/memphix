// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_nouveau.h"
#include <cerrno>
#include <dlfcn.h>
Nouveau::Requests &Nouveau::Asked()
{
    static Requests &asked = *new Requests([] {
        void *library = dlopen("libdrm.so.2", RTLD_NOW);
        const auto find = [&](auto &call, const char *name) { call = library ? reinterpret_cast<std::remove_reference_t<decltype(call)>>(dlsym(library, name)) : nullptr; };
        Kernel k{};
        find(k.write_read, "drmCommandWriteRead"), find(k.write, "drmCommandWrite"), find(k.close, "drmCloseBufferHandle");
        if (!k.write_read) k.write_read = [](int, unsigned long, void *, unsigned long) { return -ENOSYS; };
        if (!k.write) k.write = [](int, unsigned long, void *, unsigned long) { return -ENOSYS; };
        if (!k.close) k.close = [](int, uint32_t) { return -ENOSYS; };
        return k;
    }());
    return asked;
}
#define EXPORTED extern "C" __attribute__((visibility("default"), used))
EXPORTED int drmCommandWriteRead(int fd, unsigned long command, void *data, unsigned long size) { return Nouveau::Asked().WriteRead(fd, command, data, size); }
EXPORTED int drmCommandWrite(int fd, unsigned long command, void *data, unsigned long size) { return Nouveau::Asked().Write(fd, command, data, size); }
EXPORTED int drmCloseBufferHandle(int fd, uint32_t handle) { return Nouveau::Asked().Close(fd, handle); }

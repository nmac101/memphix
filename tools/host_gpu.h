// SPDX-License-Identifier: GPL-2.0-or-later
// Host selection for the existing Gpu::Backend contract.
#pragma once
#include "host_metal.h"
#include <cstdlib>
#include <cstring>
#ifdef NEO98_WITH_VULKAN
#include "../src/gpu_backend.h"
#include "host_opengl.h"
#include "host_vulkan.h"
#endif
namespace HostGpu
{
// NEO98_GPU: auto (or unset), vulkan, opengl or none.
inline Gpu::Backend *Install()
{
    const char *wanted = getenv("NEO98_GPU");
    if (wanted && !strcmp(wanted, "none")) return nullptr;
#if defined(__APPLE__)
    return HostMetal::Install();
#elif defined(NEO98_WITH_VULKAN)
    if (wanted && !strcmp(wanted, "opengl")) return HostOpenGL::Install();
    if (wanted && strcmp(wanted, "auto") && strcmp(wanted, "vulkan")) return nullptr;
    // A graphics card before the processor (llvmpipe), Vulkan before OpenGL.
    auto on_card = [](Gpu::Backend *b) { return b && !strstr(b->Name(), "llvmpipe") && !strstr(b->Name(), "softpipe") && !strstr(b->Name(), "Software"); };
    auto *vulkan = HostVulkan::Install();
    if (on_card(vulkan) || (wanted && !strcmp(wanted, "vulkan"))) return vulkan;
    auto *opengl = HostOpenGL::Install();
    return on_card(opengl) ? opengl : vulkan;
#else
    return nullptr;
#endif
}
}

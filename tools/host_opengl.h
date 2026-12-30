// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gpu { class Backend; }
namespace HostOpenGL
{
// The renderer for graphics cards without Vulkan: OpenGL 2.1 with framebuffer
// objects, through GLX on a connection of its own. Null without either.
Gpu::Backend *Install();
}

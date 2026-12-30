// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gpu { class Backend; }
namespace HostOpenGL
{
// The renderer for graphics cards without Vulkan: OpenGL 2.1 with framebuffer
// objects, through GLX on a connection of its own. Null without either.
Gpu::Backend *Install();
// Whether the installed renderer's driver takes a Direct3D shader whose stages
// hold textures of `kind` (0 none, 1 flat, 2 cube, 3 volume); for tests.
bool Compiles(const unsigned *tokens, unsigned count, bool pixel, unsigned kind);
}

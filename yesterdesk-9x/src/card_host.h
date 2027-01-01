// SPDX-License-Identifier: GPL-2.0-or-later
// What the native drivers of the card-specific 3D interfaces S3 MeTaL
// (src/metal_context.cpp) and RRedline (src/redline_context.cpp) need of the
// machine; src/x86_card_apis.cpp implements it.
#pragma once
#include "gpu_backend.h"

namespace Card
{
class Host
{
  public:
    virtual ~Host() {}
    virtual bool Read(unsigned address, void *out, unsigned bytes) = 0;
    virtual bool Write(unsigned address, const void *in, unsigned bytes) = 0;
    // Guest memory, or 0.
    virtual unsigned Allocate(unsigned bytes) = 0;
    virtual void Free(unsigned address) = 0;
    // Where guest memory lies here, or null.
    virtual void *Pointer(unsigned address, unsigned bytes) = 0;
    // Runs a function of the program.
    virtual unsigned Call(unsigned function, const unsigned *args, unsigned count) = 0;
    // The display mode of a full-screen program, and back.
    virtual bool OpenScreen(int width, int height, int bits) = 0;
    virtual void CloseScreen() = 0;
    // The modes of the monitor: width, height, bits and rate.
    virtual bool Mode(unsigned index, unsigned *mode) = 0;
    // The inside of a window on the screen: left, top, right, bottom.
    virtual bool Client(unsigned window, int *rect) = 0;
    // Puts a picture in the format of the screen on the monitor, or one of 32 bits
    // into the window when no screen is open. The bytes stay the monitor's
    // until the next one; a surface without bits takes them away.
    virtual void Show(unsigned window, const Gpu::Surface &picture) = 0;
    // Waits for the next picture of the monitor.
    virtual void Pace() = 0;
    // 256 values each for red, green and blue; null is the straight line.
    virtual void Gamma(const unsigned char *ramp) = 0;
};
} // namespace Card

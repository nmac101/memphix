# PowerVR SGL

`SGL.DLL` is VideoLogic's library for the PowerVR PCX1 and PCX2 cards (Apocalypse
3D, Matrox m3D). `src/x86_sgl.cpp` is a native driver with that name on the
port's rasterizer, as `GLIDE2X.DLL` is for the 3dfx cards. The loader takes it
wherever the program names the file, and `NEO98_NO_SGL=1` hides it.

It provides **PowerSGL Direct** (`sgltri_*` with the device and texture
functions of `sgl_*`), by name and by the ordinals of version 4.1.1.5. The
older high-level half of SGL (display lists, cameras, meshes, lights, `sgl_render`,
the BMP loaders) and `sgltri_renderstrip` are missing exports, so a program that
needs them fails to start instead of showing nothing.

- **Picture.** The card sorts a whole picture, so the driver collects the
  primitives and draws them in `sgltri_render`: opaque ones against 1/w, then
  translucent ones by the order the program selects.
- **DirectDraw mode.** The driver opens the screen through the program's
  `DDRAW.DLL`, calls the 2D callback with the back buffer, and flips.
- **Address mode.** It draws where the callback points, in video memory or in
  ordinary memory.
- **16-bit pictures** are 5-5-5, the display's format.
- **Fog** is computed for each pixel with the halving table of the card.
- **Differences from a card.** Smooth shading uses the full colour of each
  vertex, where the chip varies only the brightness. Overlapping translucent
  faces of one call are all blended, where the chip shows the nearest. The 4x4
  mip filter gives the result of the 2x2 one. The order of translucent faces is
  the same for the whole picture, not per 32x32 region.
- **Not built:** shadow and light volumes. `sgltri_shadow` sets
  `sgl_err_failed_init` in a picture that was started with them.

The facts come from the driver source and manuals Imagination Technologies
published (<https://github.com/powervr-graphics/PowerVR-Series1>, MIT) and from
the export list and measurements of a wrapper
(<https://github.com/z2k-retro/pvr-sgl-wrapper>, MIT); no code was taken from
them.

`tools/test_sgl_host.py` draws with `tools/sgl_fixture.c` and compares the
pixels.

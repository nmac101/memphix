# S3 MeTaL

MeTaL is S3's own 3D interface for the Savage cards. Unreal, Unreal
Tournament, Deus Ex, Rune, Wheel of Time and Star Trek: Deep Space Nine - The
Fallen have a renderer for it.

- `METAL.DLL` is native (`src/x86_card_apis.cpp`) and replaces a copy a program
  brings along, which would drive a real card. It exports `mtlOpen`, which
  hands out an interface of 44 cdecl methods.
- `src/metal_context.cpp` draws them through `Gpu::Backend`. The card is a
  Savage4 with 32 MB; all buffers have 32 bits of colour, 24 of depth and 8 of
  stencil, whatever the mode asks for.
- S3TC textures stay compressed when the graphics card can sample them. The
  other formats become 32-bit or, with a palette, 8-bit textures.
- A vertex format without Z compares W. The depth is then `1 - 1/w`.
- These fail with an error of MeTaL, because no published text describes them:
  fog from a table, `MTL_LOGTEX_INTENSITY_ALPHA`, the registers and the command
  queue of the chip (`mtlX...`), the DirectDraw surfaces behind the buffers and
  combinations of texture stages that Direct3D 7 has no name for.
- `NEO98_NO_CARD_APIS=1` hides the interface, as on a machine with another card.

Test: `tools/test_metal_host.py`.

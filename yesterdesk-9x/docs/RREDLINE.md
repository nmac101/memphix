# RRedline

RRedline is the Windows interface of Rendition's Verite cards. Quake II has a
renderer for it.

- `REDLINE.DLL` (134 functions, `VL_...`) and `VERITE.DLL` (58, `V_...`) are
  native (`src/x86_card_apis.cpp`) and replace copies a program brings along,
  which would drive a real card.
- A program builds lists of packets and issues them. `src/redline_context.cpp`
  runs a list at once, on `Gpu::Backend`. The functions of `REDLINE.DLL` write
  the same packets a program may write itself.
- The board is a V2200 with 8 MB. Its memory is guest memory, so a locked
  buffer is the memory itself. Triangles go into buffers of 16 bits; the
  8-bit formats are for textures, copies and the screen.
- A list that is full is run and goes on; its callback is never called. An
  error handler runs at the next call that issues a list or changes the display.
- Triangles with a logic operation, YUV or a partial plane mask fail with
  `V_CANNOT_ISSUE_COMMANDS`. `V_GetBufferDC` fails too.
- Smooth lines are drawn plain, smooth edges not at all, and a stereo picture
  shows one eye. Colours follow the perspective of `Q`, a card draws them
  straight. The offset of the dither pattern and `VL_SetSrcColorNoPad` have no
  effect.
- `NEO98_NO_CARD_APIS=1` hides the interface, as on a machine with another card.

No text of Rendition's was at hand. What is known comes from
[open-verite-sdk](https://github.com/neetburst/open-verite-sdk), a rewrite of
the two libraries.

Speedy3D, the interface for DOS (vQuake), is not here: it is linked into each
program and programs the chip itself, so it needs an emulated card in the DOS
machine.

Test: `tools/test_redline_host.py`.

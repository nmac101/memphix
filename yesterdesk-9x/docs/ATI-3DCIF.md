# The ATI 3D C Interface

`ATI3DCIF.DLL` is the interface ATI gave game makers for its 3D Rage cards
(Rage II, Rage Pro). `src/x86_ati3dcif.cpp` is a native driver with that name
on the port's rasterizer, as `GLIDE2X.DLL` is for the 3dfx cards. The loader
takes it wherever the program names the file, and `NEO98_NO_ATI3DCIF=1` hides
it.

The interface owns no screen. The program makes a flip chain, a Z buffer and
its textures with DirectDraw, locks them, and hands the addresses over; the
driver draws with `Gpu::Backend::Draw` onto those bytes, and the program flips.

- **Exports.** Each function is there as `_ATI3DCIF_<name>@<bytes>` and as a
  variable `ATI3DCIF_<name>_lib` that holds its address. The ordinals of ATI's
  file are not known here, so an import by ordinal fails.
- **Card.** `ATI3DCIF_GetInfo` answers as a 3D Rage Pro (chip 409h).
- **16-bit pictures** are 5-5-5, the display's format, also when the program
  names 5-6-5.
- **`C3D_RECT`.** The right and bottom edges are inside: MechWarrior 2 passes
  639 and 479 for the whole screen.
- **Answers `C3D_EC_NOTIMPYET`:** `ATI3DCIF_LoadObject`,
  `ATI3DCIF_RenderIndexedPrim`, rectangles, strips of quadrilaterals, the
  destination alpha test and the enhanced colour range. The public
  documentation does not say how they work, or the display has no alpha.
  Tiled textures answer `C3D_EC_CHIPCAPABILITY`, and `GetInfo` offers none of
  these.

The facts come from ATI's *3D Rage SDK* guide (SDK-C02700, on archive.org),
from glrage (<https://github.com/ata4/glrage>) and from the measurements on
real cards of velocity9x (<https://github.com/michaeldale/velocity9x>); no code
was taken from them.

`tools/test_ati3dcif_host.py` draws with `tools/ati3dcif_fixture.c` and compares
the pixels.

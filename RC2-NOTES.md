# Casting OS 0.7 RC2

RC2 fixes the grid artifact reported at 1280w. Previously, each logical design pixel was independently alpha-composited across fractional destination pixels, causing overlapping fractional coverage to leave dark seams.

- Lines, rings, disks, and Wi-Fi arcs now rasterize directly on the selected UI canvas using 16 subpixel samples on geometric edges; conservative inside/outside tests skip unnecessary sampling.
- Rectangles retain exact area coverage. Text uses a 2× grayscale Noto Sans glyph atlas generated from the bundled font at build time, then integrates coverage over each destination pixel and composites once.
- Original design coordinates, text advances, 854w/1280w options, aspect ratio, monochrome palette, status bar, and animation behavior are retained. No full-screen supersampling buffer or graphics accelerator is required.
- Regression tests verify uniform opaque and translucent fills and fractional edge coverage at 854×480, 1280×720, 1280×800, and 640×480.

Pillow is required at build time to generate the font atlas; no new runtime dependency is introduced. Physical performance and visual quality on the HP Pavilion remain to be verified. RC2 inherits RC1’s prerelease policy and signed update chain.

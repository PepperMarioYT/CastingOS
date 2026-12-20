# Casting OS 0.7 Beta 6

One small receiver interface change: Settings → Display → Interface resolution
now offers **854w** (default) and **1280w**. Each caps the raster width, preserving
the active display aspect ratio without upscaling smaller modes. The existing
1024-pixel height safety cap is retained for tall displays.

Examples for 854w: 854 × 480 (1920 × 1080), 854 × 533 (1280 × 800),
854 × 683 (1280 × 1024), and 854 × 640 (1024 × 768).
The prior 480p setting migrates automatically to 854w; 1280w is unchanged.
The display scanout resolution, early bootloader splash and native KVMCast
sender quality presets remain unchanged.

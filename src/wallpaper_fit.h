#pragma once
// Pure math: where Windows draws the wallpaper image on its canvas (a monitor, or the whole
// virtual screen for Span). Used to reproduce the exact wallpaper region under the widget.

enum class WallpaperFit { Center, Tile, Stretch, Fit, Fill, Span };

struct WallpaperRect {
    float x = 0, y = 0, width = 0, height = 0;  // canvas pixels
};

// For Tile, the rect is one tile anchored at the canvas origin (repeat it).
// For Span, the canvas is the virtual-screen bounding box and the image is Fill-ed onto it.
WallpaperRect computeWallpaperRect(WallpaperFit fit, float imageWidth, float imageHeight, float canvasWidth,
                                   float canvasHeight);

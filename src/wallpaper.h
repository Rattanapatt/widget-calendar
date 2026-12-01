#pragma once
// Finding and decoding the desktop wallpaper for the Liquid Glass background pass.

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "wallpaper_fit.h"

struct WallpaperSource {
    std::wstring path;          // image file; empty = solid colour
    WallpaperFit fit = WallpaperFit::Fill;
    uint32_t background = 0;    // 0xRRGGBB, shown where the image doesn't cover (Fit/Center) or solid colour
    RECT canvas{};              // screen pixels: the monitor, or the virtual screen for Span

    friend bool operator==(const WallpaperSource& a, const WallpaperSource& b) {
        return a.path == b.path && a.fit == b.fit && a.background == b.background && EqualRect(&a.canvas, &b.canvas);
    }
};

// Wallpaper shown on `monitor` (requires COM initialised on this thread).
bool QueryWallpaper(HMONITOR monitor, WallpaperSource& out);

struct WallpaperImage {
    UINT width = 0, height = 0;              // decoded (possibly downscaled) size
    UINT sourceWidth = 0, sourceHeight = 0;  // original file size (for fit math)
    std::vector<uint8_t> bgra;               // width * height * 4, opaque BGRA
};

// Decodes the wallpaper, downscaled to at most `resolutionScale` x its on-screen size.
bool LoadWallpaperImage(const WallpaperSource& source, float resolutionScale, WallpaperImage& out);

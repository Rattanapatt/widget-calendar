#include "wallpaper_fit.h"

#include <algorithm>

WallpaperRect computeWallpaperRect(WallpaperFit fit, float iw, float ih, float cw, float ch) {
    if (iw <= 0 || ih <= 0) return {0, 0, cw, ch};
    auto centred = [&](float w, float h) { return WallpaperRect{(cw - w) * 0.5f, (ch - h) * 0.5f, w, h}; };
    switch (fit) {
        case WallpaperFit::Tile:
            return {0, 0, iw, ih};
        case WallpaperFit::Center:
            return centred(iw, ih);
        case WallpaperFit::Stretch:
            return {0, 0, cw, ch};
        case WallpaperFit::Fit: {
            const float s = std::min(cw / iw, ch / ih);
            return centred(iw * s, ih * s);
        }
        case WallpaperFit::Fill:
        case WallpaperFit::Span:
        default: {
            const float s = std::max(cw / iw, ch / ih);
            return centred(iw * s, ih * s);
        }
    }
}

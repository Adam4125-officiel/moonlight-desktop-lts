#include "menusurface.h"

#include <QHash>

#include <cmath>
#include <cstring>

SDL_Surface* menuSurface(const QImage& image)
{
    if (image.isNull()) {
        return nullptr;
    }

    // Both are 32 bit numbers with alpha in the highest byte
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    SDL_Surface* surface = argb.isNull() ? nullptr :
        SDL_CreateRGBSurfaceWithFormat(0, argb.width(), argb.height(), 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) {
        return nullptr;
    }

    for (int y = 0; y < argb.height(); y++) {
        memcpy(static_cast<Uint8*>(surface->pixels) + size_t(y) * surface->pitch, argb.constScanLine(y), size_t(argb.width()) * 4);
    }
    SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_BLEND);
    return surface;
}

namespace {

constexpr double SDR_WHITE_NITS = 203;

double srgbToLinear(int value)
{
    const double v = value / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

// SMPTE ST 2084. 1.0 is 10000 nits.
Uint32 pqFromNits(double nits)
{
    const double y = std::pow(qBound(0.0, nits / 10000, 1.0), 0.1593017578125);
    return Uint32(std::lround(255 * std::pow((0.8359375 + 18.8515625 * y) / (1 + 18.6875 * y), 78.84375)));
}

Uint32 hdr10Color(Uint32 rgb)
{
    const double r = SDR_WHITE_NITS * srgbToLinear((rgb >> 16) & 0xFF);
    const double g = SDR_WHITE_NITS * srgbToLinear((rgb >> 8) & 0xFF);
    const double b = SDR_WHITE_NITS * srgbToLinear(rgb & 0xFF);

    // BT.709 to BT.2020
    return pqFromNits(0.6274 * r + 0.3293 * g + 0.0433 * b) << 16 |
           pqFromNits(0.0691 * r + 0.9195 * g + 0.0114 * b) << 8 |
           pqFromNits(0.0164 * r + 0.0880 * g + 0.8956 * b);
}

}

void convertMenuSurfaceToHdr10(SDL_Surface* surface)
{
    if (surface == nullptr || surface->format->format != SDL_PIXELFORMAT_ARGB8888) {
        return;
    }

    // Nearly all pixels have the same few colors
    QHash<Uint32, Uint32> known;
    Uint32 lastColor = 0;
    Uint32 lastResult = hdr10Color(0);

    for (int y = 0; y < surface->h; y++) {
        Uint32* line = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + size_t(y) * surface->pitch);
        for (int x = 0; x < surface->w; x++) {
            const Uint32 color = line[x] & 0x00FFFFFF;
            if (color != lastColor) {
                const auto found = known.constFind(color);
                lastResult = found != known.constEnd() ? *found : *known.insert(color, hdr10Color(color));
                lastColor = color;
            }
            line[x] = (line[x] & 0xFF000000) | lastResult;
        }
    }
}

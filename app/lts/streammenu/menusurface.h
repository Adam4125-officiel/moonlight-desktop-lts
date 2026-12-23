#pragma once

#include "SDL_compat.h"

#include <QImage>

// The image as the ARGB8888 surface that the renderers want for an overlay. Null if there is no image or no memory.
SDL_Surface* menuSurface(const QImage& image);

// Converts the sRGB colors of an ARGB8888 surface to HDR10 (BT.2020 with the PQ curve), with white at 203 nits as
// libplacebo does it. For a renderer that copies the overlay into an HDR picture without converting it: there, plain
// white would be as bright as the display can get. Works on any thread.
void convertMenuSurfaceToHdr10(SDL_Surface* surface);

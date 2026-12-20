/* SPDX-License-Identifier: GPL-2.0-or-later
 * Pure dimension policy, no libobs dependencies. Input larger than cap passes through.
 */
#ifndef MKFX_UPSCALE_LIMITS_H
#define MKFX_UPSCALE_LIMITS_H
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#define MKFX_UPSCALE_MAX_SIDE 3072u
#define MKFX_UPSCALE_MAX_PIXELS 5500000ull
struct mkfx_upscale_dimensions { uint32_t width, height; bool limited; };
static inline struct mkfx_upscale_dimensions
mkfx_upscale_calculate(uint32_t width, uint32_t height, double scale)
{
    struct mkfx_upscale_dimensions result = {width, height, false};
    if (!width || !height) return result;
    if (!(scale >= 1.0)) scale = 1.0; /* also catches NaN */
    if (scale > 2.0) scale = 2.0;
    if (width > MKFX_UPSCALE_MAX_SIDE || height > MKFX_UPSCALE_MAX_SIDE ||
        (uint64_t)width * (uint64_t)height > MKFX_UPSCALE_MAX_PIXELS) {
        result.limited = scale > 1.0;
        return result;
    }
    double allowed = 2.0;
    double side_w = (double)MKFX_UPSCALE_MAX_SIDE / width;
    double side_h = (double)MKFX_UPSCALE_MAX_SIDE / height;
    double pixels = sqrt((double)MKFX_UPSCALE_MAX_PIXELS / ((double)width * height));
    if (side_w < allowed) allowed = side_w;
    if (side_h < allowed) allowed = side_h;
    if (pixels < allowed) allowed = pixels;
    if (allowed < 1.0) allowed = 1.0;
    if (scale > allowed) { scale = allowed; result.limited = true; }
    uint32_t w = (uint32_t)((double)width * scale + 0.5);
    uint32_t h = (uint32_t)((double)height * scale + 0.5);
    if (w > MKFX_UPSCALE_MAX_SIDE) w = MKFX_UPSCALE_MAX_SIDE;
    if (h > MKFX_UPSCALE_MAX_SIDE) h = MKFX_UPSCALE_MAX_SIDE;
    while ((uint64_t)w * (uint64_t)h > MKFX_UPSCALE_MAX_PIXELS) {
        if (w >= h && w > width) --w;
        else if (h > height) --h;
        else break;
        result.limited = true;
    }
    result.width = w < width ? width : w;
    result.height = h < height ? height : h;
    return result;
}
/* Pure policy helper: identity and capped-input passes do not need a GPU pass. */
static inline bool mkfx_upscale_needs_render(uint32_t in_w, uint32_t in_h,
                                            uint32_t out_w, uint32_t out_h)
{
    return in_w && in_h && out_w && out_h &&
           (in_w != out_w || in_h != out_h);
}
#endif

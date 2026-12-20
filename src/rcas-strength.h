/* SPDX-License-Identifier: GPL-2.0-or-later
 * Pure RCAS strength mapping, independent of libobs for unit tests.
 * 0% bypasses; 100% equals legacy 0 stops (maximum).
 */
#ifndef MKFX_RCAS_STRENGTH_H
#define MKFX_RCAS_STRENGTH_H
#include <math.h>
static inline double mkfx_rcas_clamp_percent(double percent)
{
    if (!(percent >= 0.0)) return 0.0;
    return percent > 100.0 ? 100.0 : percent;
}
static inline double mkfx_rcas_stops_to_percent(double stops)
{
    if (!(stops >= 0.0)) stops = 0.0;
    if (stops > 2.0) stops = 2.0;
    return 100.0 * exp2(-stops);
}
static inline float mkfx_rcas_percent_to_stops(double percent)
{
    percent = mkfx_rcas_clamp_percent(percent);
    /* Zero uses OBS pass-through; this finite sentinel is never rendered. */
    if (percent == 0.0) return 16.0f;
    return (float)-log2(percent / 100.0);
}
#endif

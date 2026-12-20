/* Dimension-limit unit tests, no OBS required. Return nonzero on failure. */
#include "../src/upscale-limits.h"
#include <stdio.h>
#include <math.h>
static int check(const char *name, uint32_t w, uint32_t h,
                 double scale, uint32_t want_w, uint32_t want_h, int limited)
{
    struct mkfx_upscale_dimensions d = mkfx_upscale_calculate(w,h,scale);
    if(d.width != want_w || d.height != want_h || (int)d.limited != limited) {
        fprintf(stderr,"%s: got %ux%u limit=%d; expected %ux%u limit=%d\n",
                name,d.width,d.height,d.limited,want_w,want_h,limited);
        return 1;
    }
    return 0;
}
int main(void)
{
    int failures=0;
    failures+=check("zero",0,0,2.0,0,0,0);
    failures+=check("native",1920,1080,1.0,1920,1080,0);
    failures+=check("1.5x",1920,1080,1.5,2880,1620,0);
    failures+=check("2x capped",1920,1080,2.0,3072,1728,1);
    failures+=check("720p 2x",1280,720,2.0,2560,1440,0);
    failures+=check("1440p capped",2560,1440,2.0,3072,1728,1);
    failures+=check("4k bypass",3840,2160,2.0,3840,2160,1);
    failures+=check("nan scale",1920,1080,NAN,1920,1080,0);
    failures+=check("invalid scale",1920,1080,-5.0,1920,1080,0);
    if(mkfx_upscale_needs_render(1920,1080,1920,1080)) {
        fputs("identity scale should bypass GPU\n",stderr); ++failures;
    }
    if(mkfx_upscale_needs_render(3840,2160,3840,2160)) {
        fputs("capped 4k source should bypass GPU\n",stderr); ++failures;
    }
    if(!mkfx_upscale_needs_render(1280,720,1920,1080)) {
        fputs("real upscaling should render GPU pass\n",stderr); ++failures;
    }
    if(mkfx_upscale_needs_render(0,0,0,0)) {
        fputs("invalid dimensions should bypass GPU\n",stderr); ++failures;
    }
    if(failures) return 1;
    puts("Upscale dimension limits and bypass: 13 checks passed");
    return 0;
}

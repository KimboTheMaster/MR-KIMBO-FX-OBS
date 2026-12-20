/* RCAS intensity conversion tests, no OBS runtime required. */
#include "../src/rcas-strength.h"
#include <math.h>
#include <stdio.h>
static int close_to(const char *name, double actual, double expected)
{
    if (fabs(actual-expected)>0.001) {
        fprintf(stderr,"%s: got %.6f expected %.6f\n",name,actual,expected);
        return 1;
    }
    return 0;
}
int main(void)
{
    int fails=0;
    fails+=close_to("0 percent bypass",mkfx_rcas_percent_to_stops(0),16);
    fails+=close_to("25 percent",mkfx_rcas_percent_to_stops(25),2);
    fails+=close_to("50 percent",mkfx_rcas_percent_to_stops(50),1);
    fails+=close_to("100 percent",mkfx_rcas_percent_to_stops(100),0);
    fails+=close_to("clamp negative",mkfx_rcas_clamp_percent(-1),0);
    fails+=close_to("clamp over 100",mkfx_rcas_clamp_percent(200),100);
    fails+=close_to("clamp nan",mkfx_rcas_clamp_percent(NAN),0);
    fails+=close_to("legacy 0 stops",mkfx_rcas_stops_to_percent(0),100);
    fails+=close_to("legacy 1 stop",mkfx_rcas_stops_to_percent(1),50);
    fails+=close_to("legacy 2 stops",mkfx_rcas_stops_to_percent(2),25);
    fails+=close_to("legacy 1.25 stops",mkfx_rcas_stops_to_percent(1.25),42.04482);
    if (fails) return 1;
    puts("RCAS percent mapping and legacy migration: 11 checks passed");
    return 0;
}

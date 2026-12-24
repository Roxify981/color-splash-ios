#include "CSViewport.h"
#include <math.h>

bool cs_fit(uint32_t dw, uint32_t dh, uint32_t gw, uint32_t gh, CSViewport *out) {
    if (!out) return false;
    *out = (CSViewport){0,0,0,0};
    if (!dw || !dh || !gw || !gh) return false;
    uint32_t w=dw, h=dh;
    if ((uint64_t)dw*gh >= (uint64_t)dh*gw) w=(uint32_t)((uint64_t)dh*gw/gh);
    else h=(uint32_t)((uint64_t)dw*gh/gw);
    if (!w || !h) return false;
    *out=(CSViewport){(dw-w)/2,(dh-h)/2,w,h};
    return true;
}

bool cs_gamepad_point(CSViewport r, uint32_t dw, uint32_t dh, double vw, double vh,
    double lx, double ly, uint32_t gw, uint32_t gh, uint32_t *x, uint32_t *y) {
    if (!x || !y || !gw || !gh || !r.w || !r.h || r.w>dw || r.h>dh ||
        r.x>dw-r.w || r.y>dh-r.h || !isfinite(vw) || !isfinite(vh) ||
        vw<=0 || vh<=0 || !isfinite(lx) || !isfinite(ly) ||
        lx<0 || ly<0 || lx>=vw || ly>=vh) return false;
    // Divide first: avoids overflow when a very large finite view size is supplied.
    const double px=(lx/vw)*dw, py=(ly/vh)*dh;
    if (px<r.x || py<r.y || px>=r.x+r.w || py>=r.y+r.h) return false;
    *x=(uint32_t)fmin(gw-1,((px-r.x)/r.w)*gw);
    *y=(uint32_t)fmin(gh-1,((py-r.y)/r.h)*gh);
    return true;
}

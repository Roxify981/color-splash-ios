#include "CSPointerArbiter.h"
#include <math.h>
#include <stddef.h>
static float fclip(float x,float lo,float hi) {return fminf(hi,fmaxf(lo,x));}
static float unit(float x) {return isfinite(x)?fclip(x,-1,1):0;}
static bool valid(float x,float y) {return isfinite(x)&&isfinite(y)&&x>=0&&x<=1&&y>=0&&y<=1;}
static float coord(float x) {return fclip(x,0,nextafterf(1,0));}
void cs_pa_set_aspect(CSPointerArbiter* a,double ratio) {
    if(a)a->aspect=isfinite(ratio)&&ratio>=0.25&&ratio<=8 ? ratio:16.0/9.0;
}
void cs_pa_init(CSPointerArbiter* a,double ratio) {
    if(!a)return;
    *a=(CSPointerArbiter){0};
    cs_pa_set_aspect(a,ratio);a->cursorX=a->cursorY=.5f;
}
static void suppress_virtual(CSPointerArbiter* a) {
    a->virtualPending=false;
    a->virtualSuppressed=a->virtualPressed;
    // If guest last saw a virtual contact, report up before any other source
    // gets a down. Never convert a source takeover into a cross-screen drag.
    if(a->previousOwner==CS_POINTER_VIRTUAL)a->virtualGap=true;
}
void cs_pa_clear(CSPointerArbiter* a) {
    if(!a)return;
    a->directDown=a->directPending=false;
    a->directGap=a->previousOwner==CS_POINTER_DIRECT;
    suppress_virtual(a);
}
void cs_pa_cancel_direct(CSPointerArbiter* a) {
    if(!a)return;
    a->directDown=a->directPending=false;
    if(a->previousOwner==CS_POINTER_DIRECT)a->directGap=true;
}
void cs_pa_cancel_virtual(CSPointerArbiter* a) {
    if(!a)return;
    a->virtualPressed=false;
    suppress_virtual(a);
}
void cs_pa_direct(CSPointerArbiter* a,bool down,float x,float y) {
    if(!a)return;
    if(!down) {
        if(a->directDown && a->previousOwner==CS_POINTER_DIRECT)a->directGap=true;
        a->directDown=false;return;
    }
    if(!valid(x,y)){cs_pa_cancel_direct(a);return;}
    a->directX=coord(x);a->directY=coord(y);
    if(!a->directDown) {
        // Direct input preempts virtual even when both occur before next poll.
        suppress_virtual(a);
        a->directPending=true;a->directTapX=a->directX;a->directTapY=a->directY;
    }
    a->directDown=true;
}
void cs_pa_virtual(CSPointerArbiter* a,float vx,float vy,bool pressed,double dt) {
    if(!a)return;
    if(!isfinite(dt)||dt<0)dt=0;
    if(dt>.1)dt=.1; // a suspended app never teleports the cursor
    vx=unit(vx);vy=unit(vy);
    float norm=hypotf(vx,vy);
    if(norm>1){vx/=norm;vy/=norm;}
    const double speed=.75; // content heights per second, same physical speed on both axes
    const double ratio=(a->aspect>=.25&&a->aspect<=8)?a->aspect:16.0/9;
    a->cursorX=coord(a->cursorX+(float)(vx*dt*speed/ratio));
    a->cursorY=coord(a->cursorY-(float)(vy*dt*speed));
    if(!pressed) {
        if(a->virtualPressed&&a->previousOwner==CS_POINTER_VIRTUAL)a->virtualGap=true;
        a->virtualPressed=false;a->virtualSuppressed=false;
        return;
    }
    if(!a->virtualPressed) {
        a->virtualSuppressed=a->directDown||a->directPending;
        if(!a->virtualSuppressed) {
            a->virtualPending=true;a->virtualTapX=a->cursorX;a->virtualTapY=a->cursorY;
        }
    }
    a->virtualPressed=true;
}
void cs_pa_read(CSPointerArbiter* a,CSPointerSample* out) {
    if(!out)return;
    *out=(CSPointerSample){CS_POINTER_NONE,false,0,0};
    if(!a)return;
    CSPointerOwner desired=CS_POINTER_NONE;
    const bool d=a->directDown||a->directPending;
    const bool v=!a->virtualSuppressed&&(a->virtualPressed||a->virtualPending);
    if(d)desired=CS_POINTER_DIRECT;
    else if(v)desired=CS_POINTER_VIRTUAL;
    // One explicit release poll when source changes or when a new contact of
    // the same source begins after a completed previous contact.
    if(a->previousOwner!=CS_POINTER_NONE &&
       (a->previousOwner!=desired ||
        (a->previousOwner==CS_POINTER_DIRECT&&a->directGap) ||
        (a->previousOwner==CS_POINTER_VIRTUAL&&a->virtualGap))) {
        if(a->previousOwner==CS_POINTER_DIRECT)a->directGap=false;
        else a->virtualGap=false;
        a->previousOwner=CS_POINTER_NONE;
        return;
    }
    if(desired==CS_POINTER_DIRECT) {
        out->down=true;out->owner=desired;
        out->x=a->directDown?a->directX:a->directTapX;
        out->y=a->directDown?a->directY:a->directTapY;
        a->directPending=false;a->directGap=false;
    } else if(desired==CS_POINTER_VIRTUAL) {
        out->down=true;out->owner=desired;
        out->x=a->virtualPressed?a->cursorX:a->virtualTapX;
        out->y=a->virtualPressed?a->cursorY:a->virtualTapY;
        a->virtualPending=false;a->virtualGap=false;
    }
    a->previousOwner=desired;
}

#ifndef CS_POINTER_ARBITER_H
#define CS_POINTER_ARBITER_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { CS_POINTER_NONE=0, CS_POINTER_DIRECT, CS_POINTER_VIRTUAL } CSPointerOwner;
typedef struct {
    CSPointerOwner owner;
    bool down;
    float x,y; // normalized top-left, from visible GamePad content only
} CSPointerSample;
typedef struct {
    double aspect;
    float cursorX,cursorY;
    float directX,directY,directTapX,directTapY,virtualTapX,virtualTapY;
    bool directDown,directPending,directGap;
    bool virtualPressed,virtualPending,virtualSuppressed,virtualGap;
    CSPointerOwner previousOwner;
} CSPointerArbiter;

// All functions must be serialized, e.g. called under the input bridge mutex.
void cs_pa_init(CSPointerArbiter*,double gamePadAspect);
void cs_pa_set_aspect(CSPointerArbiter*,double gamePadAspect);
void cs_pa_clear(CSPointerArbiter*);
// A regular release preserves a short tap until read; cancellation discards it.
void cs_pa_direct(CSPointerArbiter*,bool down,float x,float y);
void cs_pa_cancel_direct(CSPointerArbiter*);
// vx/right, vy/up in [-1,1]. pressed means hold stylus down, release lifts.
// dt is time over which the given velocities were active. Use dt=0 on abrupt
// transitions and a display-heartbeat for continuous motion. Never a guest tick.
void cs_pa_virtual(CSPointerArbiter*,float vx,float vy,bool pressed,double dt);
// Disconnect / focus loss: discard virtual click, do not disturb direct touch.
void cs_pa_cancel_virtual(CSPointerArbiter*);
void cs_pa_read(CSPointerArbiter*,CSPointerSample*);
#ifdef __cplusplus
}
#endif
#endif

#ifndef CS_TICK_CLOCK_H
#define CS_TICK_CLOCK_H

#include <stdint.h>

/* Wall-clock credit is in 1/1e9 of one simulation tick. This representation
   is exact for 30 and 60 TPS; there is no truncated integer tick duration. */
typedef struct {
    uint64_t lastNanoseconds;
    uint32_t fraction;
    unsigned tps;
    unsigned primed;
} CSTickClock;

typedef struct {
    unsigned ticks;
    double alpha;
    uint64_t droppedTicks;
} CSTickBudget;

enum { CSMaxTicksPerFrame = 8 };

static inline int CSTickClockInit(CSTickClock *c, unsigned tps) {
    if (!c) return 0;
    c->lastNanoseconds = 0;
    c->fraction = 0;
    c->primed = 0;
    c->tps = tps == 30 || tps == 60 ? tps : 0;
    return c->tps != 0;
}

/* Call on pause/resume boundaries. The first new callback sets the anchor.
   Do not reset just because the presentation preference or refresh changes. */
static inline void CSTickClockReset(CSTickClock *c) {
    if (!c) return;
    c->lastNanoseconds = 0;
    c->fraction = 0;
    c->primed = 0;
}

static inline CSTickBudget CSTickClockAdvance(CSTickClock *c, uint64_t nowNS) {
    const uint64_t scale = UINT64_C(1000000000);
    CSTickBudget b = {0u, 0.0, 0u};
    if (!c || (c->tps != 30 && c->tps != 60)) return b;
    if (!c->primed) {
        c->lastNanoseconds = nowNS;
        c->primed = 1;
        return b;
    }
    b.alpha = (double)c->fraction / (double)scale;
    /* Stale or duplicate callback: keep the most recent good anchor. */
    if (nowNS <= c->lastNanoseconds) return b;
    const uint64_t delta = nowNS - c->lastNanoseconds;
    c->lastNanoseconds = nowNS;
    /* Split the seconds before multiplying so the full uint64 time range is safe. */
    const uint64_t sub = (delta % scale) * c->tps + c->fraction;
    const uint64_t due = (delta / scale) * c->tps + sub / scale;
    c->fraction = (uint32_t)(sub % scale);
    b.alpha = (double)c->fraction / (double)scale;
    b.ticks = due > CSMaxTicksPerFrame ? (unsigned)CSMaxTicksPerFrame : (unsigned)due;
    /* Bound recovery after unexpected stalls. Report lost *wall time*, never
       fast-forward simulation state/event counters by faking skipped steps. */
    b.droppedTicks = due - b.ticks;
    return b;
}
#endif

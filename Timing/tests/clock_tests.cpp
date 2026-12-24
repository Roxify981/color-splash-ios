#include "../CSTickClock.h"
#include <initializer_list>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

constexpr uint64_t ns = 1000000000ULL;

static void runCadences(unsigned tps) {
    for (unsigned fps : {30u, 40u, 60u, 80u, 120u}) {
        CSTickClock c{}; assert(CSTickClockInit(&c,tps));
        uint64_t origin = ns * 86400 * 300, count = 0;
        for (uint64_t i=0; i<=900u*fps; ++i) {
            auto b = CSTickClockAdvance(&c, origin + i*ns/fps);
            assert(b.alpha >= 0.0 && b.alpha < 1.0 && !b.droppedTicks);
            count += b.ticks;
            assert(count == ((i*ns/fps)*tps)/ns);
        }
        assert(count == 900*tps);
    }
}

int main() {
    runCadences(30); runCadences(60);
    CSTickClock c{}; assert(!CSTickClockInit(&c,42));
    assert(!CSTickClockAdvance(&c,ns).ticks);
    assert(CSTickClockInit(&c,60));
    assert(!CSTickClockAdvance(&c,ns).ticks);
    auto a=CSTickClockAdvance(&c,ns+ns/120);
    assert(!a.ticks && std::abs(a.alpha-.5)<.000001);
    auto stale=CSTickClockAdvance(&c,ns);
    assert(stale.alpha == a.alpha && !stale.ticks);
    assert(!CSTickClockAdvance(&c,ns+ns/120).ticks);
    assert(CSTickClockAdvance(&c,ns+16666667).ticks==1);
    CSTickClockReset(&c); assert(!CSTickClockAdvance(&c,ns*120).ticks);
    auto over=CSTickClockAdvance(&c,ns*121);
    assert(over.ticks==8 && over.droppedTicks==52 && over.alpha==0.0);
    CSTickClockInit(&c,30); CSTickClockAdvance(&c,0);
    auto huge=CSTickClockAdvance(&c,std::numeric_limits<uint64_t>::max());
    assert(huge.ticks==8 && huge.droppedTicks>500000000000ULL && huge.alpha<1.0);
    // Change requested frame rate with live phase. Exactly three seconds must pass.
    CSTickClockInit(&c,60); uint64_t tm=0,q=0; CSTickClockAdvance(&c,tm);
    for (auto f: {120u,60u,30u}) {
        for(unsigned k=1;k<=f;++k) q += CSTickClockAdvance(&c,tm + k*ns/f).ticks;
        tm+=ns;
    }
    assert(q==180);
    std::puts("PASS: 30/60 TPS across 30/40/60/80/120 FPS (15 min each), rate changes, stale frames, pause, stall cap, extreme input");
}

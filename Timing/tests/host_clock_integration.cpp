// Build with -I/path/to/runtime-host/include. Synthetic engine: not gameplay.
#include "ColorSplashHost.hpp"
#include "../CSTickClock.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
struct Recorder final : colorsplash::Engine {
    unsigned rate, ticks = 0, renders = 0, closed = 0;
    bool gamePadOnly = false, paused = false, available = true;
    explicit Recorder(unsigned hz) : rate(hz) {}
    bool selectGamePadOnlyBoot() noexcept override { return gamePadOnly=true; }
    bool bootLinkedTitle() noexcept override { return gamePadOnly; }
    unsigned nativeTicksPerSecond() const noexcept override { return rate; }
    void clearInput() noexcept override {}
    void setSuspended(bool v) noexcept override { paused=v; }
    bool tick() noexcept override { assert(!paused); ++ticks; return true; }
    colorsplash::Frame renderGamePad(double alpha) noexcept override {
        assert(gamePadOnly && !paused && alpha>=0 && alpha<1); ++renders;
        return available ? colorsplash::Frame::presented : colorsplash::Frame::no_drawable;
    }
    void shutDown() noexcept override { ++closed; }
};
int main() {
    for(unsigned rate: {30u,60u}) {
        Recorder rec(rate); colorsplash::Host h(&rec); assert(h.boot());
        CSTickClock c{}; assert(CSTickClockInit(&c,h.nativeTicksPerSecond()));
        uint64_t start=1000000000ULL, ms=0; CSTickClockAdvance(&c,start);
        for(unsigned fps:{30u,60u,120u}) {
            for(unsigned i=1;i<=fps;++i) {
                rec.available=i%7!=0;
                auto b=CSTickClockAdvance(&c,start+ms+i*1000000000ULL/fps);
                assert(b.droppedTicks==0);
                for(unsigned t=0;t<b.ticks;++t) assert(h.tick());
                assert(h.render(b.alpha)==(rec.available ? colorsplash::Frame::presented : colorsplash::Frame::no_drawable));
            }
            ms+=1000000000ULL;
        }
        assert(rec.ticks==rate*3 && rec.renders==30+60+120);
        h.setPaused(colorsplash::PauseReason::settings,true);
        h.setPaused(colorsplash::PauseReason::inactive,true);
        assert(!h.tick()); CSTickClockReset(&c); ms+=5000000000ULL;
        h.setPaused(colorsplash::PauseReason::settings,false); assert(!h.tick());
        h.setPaused(colorsplash::PauseReason::inactive,false); assert(!CSTickClockAdvance(&c,start+ms).ticks);
        assert(rec.ticks==rate*3);
        h.stop(); assert(rec.closed==1);
    }
    std::puts("PASS: host + clock agree across 30/60/120 presentations, lost drawables, overlapping pauses and resume; no change to simulation TPS");
}

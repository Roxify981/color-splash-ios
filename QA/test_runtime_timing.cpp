// Exercises two real scaffold headers with a synthetic AOT adapter; no game code.
#include "ColorSplashHost.hpp"
#include "CSTickClock.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>
using namespace colorsplash;
struct Core final : Engine {
    unsigned tps, boots=0, starts=0, last=0, current=0, reset=0, stopped=0;
    bool suspended=false;
    std::vector<double> poses;
    std::vector<unsigned> states;
    explicit Core(unsigned hz) : tps(hz) {}
    bool selectGamePadOnlyBoot() noexcept override { ++starts; return true; }
    bool bootLinkedTitle() noexcept override { assert(starts==1); ++boots; return true; }
    unsigned nativeTicksPerSecond() const noexcept override { return tps; }
    void clearInput() noexcept override { ++reset; }
    void setSuspended(bool s) noexcept override { suspended=s; }
    bool tick() noexcept override {
        assert(!suspended && boots==1); last=current; ++current;
        states.push_back(current); return true;
    }
    Frame renderGamePad(double alpha) noexcept override {
        assert(!suspended && boots==1);
        poses.push_back(last+(current-last)*alpha); return Frame::presented;
    }
    void shutDown() noexcept override { ++stopped; }
};
static std::vector<unsigned> scenario(unsigned tps, unsigned fps) {
    Core core(tps); Host host(&core); assert(host.boot());
    CSTickClock clock{}; assert(CSTickClockInit(&clock,host.nativeTicksPerSecond()));
    const uint64_t sec=1000000000;
    auto update = [&](uint64_t ns) {
        auto budget=CSTickClockAdvance(&clock,ns);
        assert(!budget.droppedTicks && budget.alpha>=0 && budget.alpha<1);
        for(unsigned i=0;i<budget.ticks;++i) assert(host.tick());
        assert(host.render(budget.alpha)==Frame::presented);
    };
    auto span = [&](uint64_t origin) {
        for(unsigned i=0;i<=fps*10;++i) update(origin+(uint64_t)i*sec/fps);
    };
    span(0); assert(core.current==10*tps && core.poses.size()==10*fps+1);
    // Confirm at least 95% of the synthetic 120-mode presentations are new poses.
    unsigned distinct=0;
    for(size_t i=1;i<core.poses.size();++i)
        distinct+=(core.poses[i]>core.poses[i-1]+1e-7);
    assert(distinct*100 >= (core.poses.size()-1)*95);
    host.setPaused(PauseReason::settings,true);
    host.setPaused(PauseReason::inactive,true);
    host.setPaused(PauseReason::settings,false);
    assert(!host.tick() && host.render(.5)==Frame::no_drawable);
    CSTickClockReset(&clock);
    host.setPaused(PauseReason::inactive,false);
    core.last=core.current; // reset interpolation history before resumed render
    span(52*sec);
    assert(core.current==20*tps && core.reset==2);
    host.stop(); assert(core.stopped==1 && !host.boot());
    return core.states;
}
int main() {
    for(unsigned tps : {30u,60u}) {
        const auto baseline=scenario(tps,60);
        assert(scenario(tps,120)==baseline);
        assert(scenario(tps,30)==baseline);
    }
}

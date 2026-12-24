#include "ColorSplashHost.hpp"
#include <cassert>
#include <initializer_list>
#include <limits>
using namespace colorsplash;
struct Fake final : Engine {
    bool pad = true, start = true, tickOK = true, suspended = false;
    unsigned hz = 30, selections = 0, boots = 0, resets = 0, changes = 0, steps = 0, frames = 0, stops = 0;
    Frame frame = Frame::presented; double lastAlpha = -1;
    bool selectGamePadOnlyBoot() noexcept override { ++selections; return pad; }
    bool bootLinkedTitle() noexcept override { assert(selections == 1); ++boots; return start; }
    unsigned nativeTicksPerSecond() const noexcept override { return hz; }
    void clearInput() noexcept override { ++resets; }
    void setSuspended(bool s) noexcept override { suspended = s; ++changes; }
    bool tick() noexcept override { ++steps; return tickOK; }
    Frame renderGamePad(double a) noexcept override { ++frames; lastAlpha = a; return frame; }
    void shutDown() noexcept override { ++stops; }
};
int main() {
    { Host h(nullptr); assert(!h.boot() && !h.boot() && h.failure() == Failure::no_engine); }
    { Fake c; Host h(&c); c.pad = false; assert(!h.boot() && !h.boot() && h.failure() == Failure::no_gamepad_mode && !c.boots && c.stops == 1); }
    { Fake c; Host h(&c); c.start = false; assert(!h.boot() && h.failure() == Failure::boot_failed && c.stops == 1); }
    { Fake c; Host h(&c); c.hz = 120; assert(!h.boot() && !h.nativeTicksPerSecond() && h.failure() == Failure::invalid_tick_rate && c.stops == 1); }
    { Fake c; c.hz = 60; { Host h(&c); h.setPaused(PauseReason::inactive, true); assert(h.boot() && h.boot() && c.boots == 1 && c.suspended);
      assert(h.nativeTicksPerSecond() == 60 && !h.tick() && h.render(0.5) == Frame::no_drawable);
      h.setPaused(PauseReason::settings, true); h.setPaused(PauseReason::inactive, false); assert(c.suspended && c.changes == 1);
      h.setPaused(PauseReason::settings, false); h.setPaused(PauseReason::settings, false); assert(!c.suspended && c.changes == 2 && c.resets == 2);
      for (double a : {0.0, 0.25, 0.5, 0.75}) assert(h.render(a) == Frame::presented && c.lastAlpha == a);
      assert(h.render(std::numeric_limits<double>::quiet_NaN()) == Frame::no_drawable && h.render(1.1) == Frame::no_drawable && c.frames == 4 && c.steps == 0);
      c.frame = Frame::no_drawable; assert(h.render(0.2) == Frame::no_drawable && h.phase() == Phase::running);
      assert(h.tick() && c.steps == 1); h.setPaused(PauseReason::interrupted, true); assert(!h.tick() && c.suspended);
      h.stop(); h.stop(); assert(!h.boot() && !h.nativeTicksPerSecond()); } assert(c.stops == 1); }
    { Fake c; Host h(&c); assert(h.boot() && h.nativeTicksPerSecond() == 30); c.tickOK=false; assert(!h.tick() && h.failure() == Failure::tick_failed && c.stops == 1); }
    { Fake c; Host h(&c); assert(h.boot()); c.frame = Frame::failed; assert(h.render(0) == Frame::failed && h.failure() == Failure::render_failed && c.stops == 1); }
}

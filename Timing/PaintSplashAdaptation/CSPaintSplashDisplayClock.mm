#import "CSPaintSplashDisplayClock.h"
#import <QuartzCore/QuartzCore.h>
#include "CSOriginalCadencePolicy.hpp"
// This is the original header from pinned Paint Splash runtime/src/vk, not a
// duplicated ABI declaration. Link instead of Android/desktop refresh_clock.
#include "vk_vsync.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>

namespace {
using CSMediaClock = std::chrono::steady_clock;
int64_t steadyNS() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        CSMediaClock::now().time_since_epoch()).count();
}
std::mutex clockMutex;
gfx::refresh_clock::Clock sample{};
int64_t sampledAt = 0;
bool wanted = false;
void resetClock() {
    std::lock_guard<std::mutex> lk(clockMutex);
    sample = {}; sampledAt = 0;
}
void updateClock(CADisplayLink *link) {
    // Translate between Apple media time and C++ steady_clock by sampling
    // both clocks. Only their difference is known to share a time unit.
    const double mediaNow = CACurrentMediaTime();
    const int64_t hostNow = steadyNS();
    const double delta = link.targetTimestamp - mediaNow;
    const double period = link.targetTimestamp - link.timestamp;
    if (!std::isfinite(delta) || !std::isfinite(period) ||
        delta < -0.05 || delta > 0.12 || period < 0.002 || period > 0.1) return;
    const int64_t p = (int64_t)std::llround(period * 1e9);
    const int64_t a = hostNow + (int64_t)std::llround(delta * 1e9);
    // This starting estimate is deliberately conservative and bounded; actual
    // presentation latency must be calibrated on the iOS renderer.
    const int64_t conservativeLead = std::min<int64_t>(p + 3000000,40000000);
    std::lock_guard<std::mutex> lk(clockMutex);
    if (!wanted) return;
    sample = {a,p,conservativeLead};
    sampledAt = hostNow;
}
}
namespace gfx::refresh_clock {
void want(bool on) {
    std::lock_guard<std::mutex> lk(clockMutex);
    if (wanted == on) return;
    wanted = on;
    sample = {}; sampledAt = 0;
}
bool read(Clock& out) {
    std::lock_guard<std::mutex> lk(clockMutex);
    out = sample;
    return wanted && out.at > 0 && out.period >= 2000000 &&
        sampledAt > 0 && steadyNS() - sampledAt < 250000000;
}
void shown_at(int64_t) {
    // Do not overwrite the actual system display timeline with a CPU-side
    // submission time. True present timestamps can be added after device tests.
}
}

@class CSPaintSplashDisplayClock;
@interface CSClockLinkProxy : NSObject
@property(nonatomic, weak) CSPaintSplashDisplayClock *owner;
- (void)fire:(CADisplayLink *)link;
@end
@interface CSPaintSplashDisplayClock ()
- (void)frame:(CADisplayLink *)link;
@end
@implementation CSClockLinkProxy
- (void)fire:(CADisplayLink *)link { [_owner frame:link]; }
@end
@implementation CSPaintSplashDisplayClock {
    UIScreen *_screen;
    CADisplayLink *_link;
    NSInteger _preferenceFPS;
    NSInteger _hintedFPS;
}
- (instancetype)init {
    if ((self = [super init])) { _preferenceFPS = _hintedFPS = 30; }
    return self;
}
- (NSInteger)preferenceFPS { return _preferenceFPS; }
- (void)applyHint {
    if (@available(iOS 15.0, *)) {
        float desired = (float)_hintedFPS;
        _link.preferredFrameRateRange = CAFrameRateRangeMake(MIN(30.f,desired),desired,desired);
    } else {
        _link.preferredFramesPerSecond = _hintedFPS;
    }
}
- (NSInteger)applyPresentationFPS:(NSInteger)fps screen:(UIScreen *)screen {
    auto p = csios::plan(fps == 60 || fps ==120 ? (unsigned)fps : 30u,
                          screen.maximumFramesPerSecond > 0 ? (unsigned)screen.maximumFramesPerSecond : 60u);
    const auto change = csios::clockChange(_screen == screen, (unsigned)_hintedFPS, p.hintedHz);
    const BOOL running = _link != nil;
    _screen = screen;
    _preferenceFPS = (NSInteger)p.preference;
    _hintedFPS = (NSInteger)p.hintedHz;
    if (change == csios::DisplayClockChange::replaceScreen && running) {
        // Never reuse a CADisplayLink or a clock anchor from another screen.
        [self stop]; [self start];
    } else if (change != csios::DisplayClockChange::unchanged) {
        resetClock();
        [self applyHint];
    }
    // Duplicate requests and capped preference-only changes keep the
    // current valid sample. This avoids a transient unpaced fallback frame.
    return (NSInteger)p.builtinMultiplier;
}
- (void)start {
    if (_link || !_screen) return;
    resetClock();
    CSClockLinkProxy *proxy = [CSClockLinkProxy new]; proxy.owner = self;
    _link = [_screen displayLinkWithTarget:proxy selector:@selector(fire:)];
    [self applyHint];
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}
- (void)frame:(CADisplayLink *)link { if (link == _link) updateClock(link); }
- (void)stop { [_link invalidate]; _link = nil; resetClock(); }
- (void)dealloc { [_link invalidate]; resetClock(); }
@end

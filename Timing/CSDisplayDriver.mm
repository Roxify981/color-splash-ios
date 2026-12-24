#import "CSDisplayDriver.h"
#import <QuartzCore/QuartzCore.h>
#include <cmath>
#include "CSTickClock.h"

@class CSDisplayDriver;
@interface CSDisplayTarget : NSObject
@property(nonatomic, weak) CSDisplayDriver *owner;
- (void)fire:(CADisplayLink *)link;
@end

@interface CSDisplayDriver ()
- (void)presentFrom:(CADisplayLink *)link;
@end

@implementation CSDisplayTarget
- (void)fire:(CADisplayLink *)link { [self.owner presentFrom:link]; }
@end

@implementation CSDisplayDriver {
    CSTickClock _clock;
    __weak id<CSDisplayDriverSink> _sink;
    CADisplayLink *_link;
    NSInteger _screenMaxFPS;
}
@synthesize preferredPresentationFPS = _preferredPresentationFPS;

- (instancetype)initWithVerifiedSimulationTPS:(NSInteger)tps sink:(id<CSDisplayDriverSink>)sink {
    if (tps != 30 && tps != 60) return nil;
    if ((self = [super init])) {
        CSTickClockInit(&_clock, (unsigned)tps);
        _sink = sink;
        _preferredPresentationFPS = 60;
        _screenMaxFPS = 60;
    }
    return self;
}
- (void)applyFramePreference {
    NSInteger cap = MIN(_preferredPresentationFPS, _screenMaxFPS);
    if (@available(iOS 15.0, *)) {
        float preferred = (float)cap;
        _link.preferredFrameRateRange = CAFrameRateRangeMake(MIN(30.f,preferred), preferred, preferred);
    } else {
        _link.preferredFramesPerSecond = cap;
    }
}
- (void)setPreferredPresentationFPS:(NSInteger)fps {
    _preferredPresentationFPS = fps == 30 || fps == 120 ? fps : 60;
    [self applyFramePreference]; // does not touch simulation time
}
- (void)startOnScreen:(UIScreen *)screen {
    [self stop];
    _screenMaxFPS = MAX(1, screen.maximumFramesPerSecond);
    CSDisplayTarget *proxy = [CSDisplayTarget new];
    proxy.owner = self;
    _link = [screen displayLinkWithTarget:proxy selector:@selector(fire:)];
    [self applyFramePreference];
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}
- (void)stop {
    [_link invalidate];
    _link = nil;
    CSTickClockReset(&_clock);
}
- (void)presentFrom:(CADisplayLink *)link {
    id<CSDisplayDriverSink> sink = _sink;
    if (!sink) { [self stop]; return; }
    double ns = link.targetTimestamp * 1e9;
    if (!std::isfinite(ns) || ns < 0 || ns >= 9223372036854775808.0) return;
    CSTickBudget budget = CSTickClockAdvance(&_clock, (uint64_t)std::llround(ns));
    for (unsigned i=0; i<budget.ticks && link == _link; ++i)
        [sink stepOneFixedTick];
    if (link != _link) return;
    if (budget.droppedTicks && [sink respondsToSelector:@selector(displayDriverDroppedWallTicks:)])
        [sink displayDriverDroppedWallTicks:budget.droppedTicks];
    if (link == _link) [sink drawGamePadWithInterpolation:budget.alpha];
}
- (void)dealloc { [_link invalidate]; }
@end

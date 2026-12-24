#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@protocol CSDisplayDriverSink <NSObject>
- (void)stepOneFixedTick;
- (void)drawGamePadWithInterpolation:(double)alpha;
@optional
- (void)displayDriverDroppedWallTicks:(uint64_t)count;
@end

/// Main-thread only. Keep a strong reference to this driver while playing.
/// Inactive scenes (including Settings) should call stop and resume with startOnScreen:.
/// Reset renderer's previous snapshot to the current one on resume / scene cuts.
@interface CSDisplayDriver : NSObject
- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
- (nullable instancetype)initWithVerifiedSimulationTPS:(NSInteger)tps
                                                  sink:(id<CSDisplayDriverSink>)sink NS_DESIGNATED_INITIALIZER;
/// Settings writes 30, 60 or 120. Invalid values resolve to 60.
@property(nonatomic) NSInteger preferredPresentationFPS;
- (void)startOnScreen:(UIScreen *)screen;
- (void)stop;
@end

NS_ASSUME_NONNULL_END

#import <UIKit/UIKit.h>
NS_ASSUME_NONNULL_BEGIN
/// One owned main-thread instance. Does not invoke simulation or perform drawing.
/// Keep it running only while the statically linked guest is active.
@interface CSPaintSplashDisplayClock : NSObject
@property(nonatomic, readonly) NSInteger preferenceFPS;
/// Apply chosen FPS hint and return built-in reprojection multiplier for the
/// guest renderer. Applying upstream renderer configuration is the caller's job.
- (NSInteger)applyPresentationFPS:(NSInteger)fps screen:(UIScreen *)screen;
- (void)start;
- (void)stop;
@end
NS_ASSUME_NONNULL_END

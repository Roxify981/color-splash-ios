#pragma once
#import <UIKit/UIKit.h>
#include "CSRenderScale.h" // declares its own C linkage for Objective-C++
#ifdef __cplusplus
namespace csios { struct TitleVideoConfiguration; }
#endif

NS_ASSUME_NONNULL_BEGIN
@interface CSIOSGamePadView : UIView
@property(nonatomic,copy,nullable) void (^onDirectStylusActive)(void);
@property(nonatomic,copy,nullable) void (^onGamePadReadyChanged)(BOOL ready);
// Actual screen maximum refresh changed (not measured presentation FPS).
@property(nonatomic,copy,nullable) void (^onScreenRateChanged)(unsigned maxHz);
@property(nonatomic,readonly,getter=isGamePadReady) BOOL gamePadReady;
// Call once on main after layout/window attachment, before worker boots title.
// No Start button/menu is created.
- (BOOL)prepareForNativeBoot:(NSError * _Nullable * _Nullable)error;
// Invoke on main after renderer boot, before entering the native guest loop.
- (void)rendererDidStart;
// The host also manages guest lifecycle itself. These only manage its surface.
- (void)setSurfaceActive:(BOOL)active;
- (void)cancelStylus;
// Call on main once renderer work is quiescent but Vulkan device is valid.
// Completion occurs after upstream removes its swapchain on bridge queue.
- (void)detachSurfaceAfterQuiescence:(void (^ _Nullable)(void))completion;
- (BOOL)mapLocalPoint:(CGPoint)p toGamePadNormalizedX:(float * _Nullable)x y:(float * _Nullable)y;
- (BOOL)mapNormalizedGamePadX:(float)x y:(float)y toLocalPoint:(CGPoint * _Nullable)p;
#ifdef __cplusplus
// Called solely by the actual/title-gated settings target, never a host menu.
- (void)queueVerifiedTitleVideoConfiguration:(const csios::TitleVideoConfiguration&)config;
// Measured renderer telemetry; no inference of real GPU headroom from callbacks.
- (void)observeRenderScale:(const CSScaleObservation&)observation elapsed:(double)seconds;
#endif
@end
NS_ASSUME_NONNULL_END

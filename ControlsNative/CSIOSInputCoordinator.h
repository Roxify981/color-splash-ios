#import <UIKit/UIKit.h>
NS_ASSUME_NONNULL_BEGIN
// Objective-C view-owner interface implemented by CSIOSInputCoordinator.swift.
// Main thread only. The actual engine/render view retains this coordinator.
// Do not include a generated Swift header alongside this compatibility header.
@interface CSIOSInputCoordinator : NSObject
- (instancetype)initWithGameView:(UIView *)gameView;
- (void)setGameInputActive:(BOOL)active;
- (void)heartbeatAtTimestamp:(CFTimeInterval)timestamp;
- (void)noteDirectTouch;
// Optional explicit selection in the real title, OS consent still required.
- (void)setTitleMicrophoneConsent:(BOOL)allowed;
// Validated local title link; caller must resolve within owned bundled manual
// and render it in authentic title-owned help, not launch an external viewer.
@property(nonatomic,copy, nullable) void (^onManualRequest)(NSString *localTitleLink);
- (void)shutdown;
@end
NS_ASSUME_NONNULL_END

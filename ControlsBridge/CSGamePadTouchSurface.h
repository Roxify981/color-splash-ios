#import "CSGamePadMetalSurface.h"
NS_ASSUME_NONNULL_BEGIN
// Optional adapter for the team's direct Metal design, not Paint Splash's
// eventual Vulkan/MoltenVK backend. Unoccupied touch overlay areas hit this view.
@interface CSGamePadTouchSurface : CSGamePadMetalSurface
- (nullable instancetype)initWithFrame:(CGRect)frame
                                 device:(id<MTLDevice>)device
                           logicalWidth:(uint32_t)width logicalHeight:(uint32_t)height
                                  error:(NSError * _Nullable * _Nullable)error;
@property(nonatomic,copy,nullable) void (^onDirectStylusActive)(void);
// Host calls before settings, background, title stop, display replacement.
- (void)cancelStylus;
@end
NS_ASSUME_NONNULL_END

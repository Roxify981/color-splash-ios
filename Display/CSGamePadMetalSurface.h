#import <UIKit/UIKit.h>
#import <Metal/Metal.h>
#include <stdint.h>
NS_ASSUME_NONNULL_BEGIN

// Main thread, ARC. There is no TV input, external display role, or screen selector.
// Use the actual logical GamePad surface size from the running native backend.
@interface CSGamePadMetalSurface : UIView
- (nullable instancetype)initWithFrame:(CGRect)frame
                                 device:(id<MTLDevice>)device
                           logicalWidth:(uint32_t)width logicalHeight:(uint32_t)height
                                  error:(NSError * _Nullable * _Nullable)error;
- (instancetype)initWithFrame:(CGRect)frame NS_UNAVAILABLE;
- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_UNAVAILABLE;

// Completes a pass on a fresh/uncommitted buffer; caller commits. Source must
// be a shader-readable, resolved, normalized-or-float 2D color texture on the
// same device, with the game's logical aspect and no padded/unused border.
// Supply a resolved frame for this presentation, not a scrollable TV image.
// Caller must order any asynchronously-produced input on the GPU before this
// pass; easiest: produce and present on the same command buffer.
// YES means encoded and scheduled, not necessarily displayed at 120 Hz.
- (BOOL)encodeGamePadTexture:(id<MTLTexture>)texture
             inCommandBuffer:(id<MTLCommandBuffer>)buffer;

// Input only maps after a frame was encoded at the current drawable size.
- (BOOL)mapLocalPoint:(CGPoint)point toGamePadX:(uint32_t *)x y:(uint32_t *)y;
@end
NS_ASSUME_NONNULL_END

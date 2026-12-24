#import "CSGamePadMetalSurface.h"
#import <QuartzCore/CAMetalLayer.h>
#include "CSViewport.h"
#include <math.h>

@implementation CSGamePadMetalSurface {
    uint32_t _logicalWidth, _logicalHeight;
    uint32_t _frameWidth, _frameHeight;
    CSViewport _encodedViewport;
    id<MTLRenderPipelineState> _pipeline;
}
+ (Class)layerClass { return [CAMetalLayer class]; }

static BOOL cs_fail(NSError **error, NSString *message) {
    if (error) *error=[NSError errorWithDomain:@"GamePadOnlyDisplay" code:1
                                     userInfo:@{NSLocalizedDescriptionKey:message}];
    return NO;
}

- (instancetype)initWithFrame:(CGRect)frame device:(id<MTLDevice>)device
                  logicalWidth:(uint32_t)width logicalHeight:(uint32_t)height
                         error:(NSError **)error {
    if (!NSThread.isMainThread || !device || width==0 || height==0) {
        cs_fail(error,@"A Metal device, positive GamePad extent and main-thread initialization are required.");
        return nil;
    }
    self=[super initWithFrame:frame];
    if (!self) return nil;
    CAMetalLayer *layer=(CAMetalLayer *)self.layer;
    layer.device=device;
    layer.pixelFormat=MTLPixelFormatBGRA8Unorm_sRGB;
    layer.framebufferOnly=YES;
    CGColorSpaceRef colorSpace=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (colorSpace) { layer.colorspace=colorSpace; CGColorSpaceRelease(colorSpace); }
    self.backgroundColor=UIColor.blackColor;
    self.opaque=YES;
    _logicalWidth=width; _logicalHeight=height;
    id<MTLLibrary> library=[device newDefaultLibrary];
    id<MTLFunction> v=[library newFunctionWithName:@"cs_pad_vert"];
    id<MTLFunction> f=[library newFunctionWithName:@"cs_pad_frag"];
    if (!v || !f) {
        cs_fail(error,@"Include CSGamePadDisplay.metal in the app target's Compile Sources.");
        return nil;
    }
    MTLRenderPipelineDescriptor *d=[MTLRenderPipelineDescriptor new];
    d.vertexFunction=v; d.fragmentFunction=f;
    d.colorAttachments[0].pixelFormat=layer.pixelFormat;
    _pipeline=[device newRenderPipelineStateWithDescriptor:d error:error];
    if (!_pipeline) return nil;
    return self;
}

- (void)didMoveToWindow { [super didMoveToWindow]; [self setNeedsLayout]; }
- (void)layoutSubviews {
    [super layoutSubviews];
    CAMetalLayer *layer=(CAMetalLayer *)self.layer;
    const CGFloat scale=self.window ? self.window.screen.scale : self.traitCollection.displayScale;
    if (!(scale>0)) return;
    const double w=round(self.bounds.size.width*scale), h=round(self.bounds.size.height*scale);
    if (!(w>=1 && w<=UINT32_MAX && h>=1 && h<=UINT32_MAX)) {
        _frameWidth=_frameHeight=0;
        return;
    }
    const CGSize size=CGSizeMake(w,h);
    self.contentScaleFactor=scale;
    if (!CGSizeEqualToSize(size,layer.drawableSize)) {
        _frameWidth=_frameHeight=0;
        layer.drawableSize=size;
    }
}

- (BOOL)encodeGamePadTexture:(id<MTLTexture>)texture inCommandBuffer:(id<MTLCommandBuffer>)buffer {
    if (!NSThread.isMainThread || !self.window || !texture || !buffer ||
        texture.textureType!=MTLTextureType2D || texture.sampleCount!=1 ||
        (texture.usage!=MTLTextureUsageUnknown && !(texture.usage & MTLTextureUsageShaderRead))) return NO;
    CAMetalLayer *layer=(CAMetalLayer *)self.layer;
    if (texture.device!=layer.device || buffer.device!=layer.device ||
        buffer.status>=MTLCommandBufferStatusCommitted || self.bounds.size.width<=0 ||
        self.bounds.size.height<=0) return NO;
    [self layoutIfNeeded];
    id<CAMetalDrawable> drawable=[layer nextDrawable];
    if (!drawable || drawable.texture.width>UINT32_MAX || drawable.texture.height>UINT32_MAX) return NO;
    uint32_t dw=(uint32_t)drawable.texture.width, dh=(uint32_t)drawable.texture.height;
    CSViewport r;
    if (!cs_fit(dw,dh,_logicalWidth,_logicalHeight,&r)) return NO;
    MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture=drawable.texture;
    pass.colorAttachments[0].loadAction=MTLLoadActionClear;
    pass.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,1);
    pass.colorAttachments[0].storeAction=MTLStoreActionStore;
    id<MTLRenderCommandEncoder> enc=[buffer renderCommandEncoderWithDescriptor:pass];
    if (!enc) return NO;
    [enc setViewport:(MTLViewport){r.x,r.y,r.w,r.h,0,1}];
    [enc setRenderPipelineState:_pipeline];
    [enc setFragmentTexture:texture atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [buffer presentDrawable:drawable];
    _frameWidth=dw; _frameHeight=dh; _encodedViewport=r;
    return YES;
}

- (BOOL)mapLocalPoint:(CGPoint)point toGamePadX:(uint32_t *)x y:(uint32_t *)y {
    if (!NSThread.isMainThread || !self.window) return NO;
    [self layoutIfNeeded];
    CAMetalLayer *layer=(CAMetalLayer *)self.layer;
    if (layer.drawableSize.width!=_frameWidth || layer.drawableSize.height!=_frameHeight) return NO;
    CGRect b=self.bounds;
    return cs_gamepad_point(_encodedViewport,_frameWidth,_frameHeight,b.size.width,b.size.height,
        point.x-b.origin.x,point.y-b.origin.y,_logicalWidth,_logicalHeight,x,y);
}
@end

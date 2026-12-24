#import "CSGamePadTouchSurface.h"
#import "CSPaintInput.h"
@implementation CSGamePadTouchSurface {
    UITouch *_primary;
    uint32_t _gameW,_gameH;
    CGRect _previousBounds;
    CGFloat _previousScale;
}
- (instancetype)initWithFrame:(CGRect)frame device:(id<MTLDevice>)device logicalWidth:(uint32_t)width logicalHeight:(uint32_t)height error:(NSError **)error {
    self=[super initWithFrame:frame device:device logicalWidth:width logicalHeight:height error:error];
    if(self){_gameW=width;_gameH=height;self.multipleTouchEnabled=YES;}
    return self;
}
- (void)cancelStylus {
    _primary=nil;
    cs_ps_input_cancel_touch();
}
- (void)didMoveToWindow {
    [super didMoveToWindow];
    if(!self.window) [self cancelStylus];
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat scale=self.window ? self.window.screen.scale : self.traitCollection.displayScale;
    if(!CGRectEqualToRect(_previousBounds,self.bounds) || _previousScale!=scale) {
        [self cancelStylus];
        _previousBounds=self.bounds;_previousScale=scale;
    }
}
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if(_primary) return;
    for(UITouch *t in touches) {
        uint32_t x,y;
        if([self mapLocalPoint:[t locationInView:self] toGamePadX:&x y:&y]) {
            _primary=t;
            if(self.onDirectStylusActive) self.onDirectStylusActive();
            cs_ps_input_touch_pixel(true,x,y,_gameW,_gameH);
            break;
        }
    }
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if(!_primary || ![touches containsObject:_primary]) return;
    uint32_t x,y;
    if([self mapLocalPoint:[_primary locationInView:self] toGamePadX:&x y:&y]) {
        cs_ps_input_touch_pixel(true,x,y,_gameW,_gameH);
    } else [self cancelStylus];
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if(_primary && [touches containsObject:_primary]) {_primary=nil;cs_ps_input_touch_pixel(false,0,0,0,0);}
}
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if(_primary && [touches containsObject:_primary]) [self cancelStylus];
}
@end

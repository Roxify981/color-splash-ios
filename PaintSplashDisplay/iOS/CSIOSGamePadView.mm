#import "CSIOSGamePadView.h"
#import "CSIOSNativeWindow.h"
#import "CSPaintSplashDisplayClock.h"
#import "CSNativeInputBridge.h"
#import <dispatch/dispatch.h>
#include "CSPaintSplashDisplay.hpp"
#include "CSIOSSurfaceLifecycle.hpp"
#include "CSPaintSplashTitleRenderer.hpp"
#include "CSVideoRequestGate.hpp"
#include "game_state.h"
#include "vk/vk_window.h"
#if defined(CS_IOS_RENDER_TELEMETRY)
#include "CSIOSRenderTelemetry.h"
#endif
#include <cmath>
#include <algorithm>
#include <limits>
#include <memory>
extern "C" void cs_ios_settings_trace(const char*,unsigned,unsigned,unsigned) noexcept;
extern "C" void cs_ios_perf_set_active(bool) noexcept;

namespace {
constexpr uint32_t kLogicalWidth=854,kLogicalHeight=480;
unsigned screenRate(UIScreen* s){return s.maximumFramesPerSecond>0?(unsigned)s.maximumFramesPerSecond:60u;}
// Keep quality telemetry conservative until actual GPU measurements reach bridge.
CSThermal thermal(NSProcessInfoThermalState t){
    switch(t) {
    case NSProcessInfoThermalStateFair:return CSThermalFair;
    case NSProcessInfoThermalStateSerious:return CSThermalSerious;
    case NSProcessInfoThermalStateCritical:return CSThermalCritical;
    default:return CSThermalNominal;
    }
}
}
@implementation CSIOSGamePadView {
    UIView *_curtain;
    UITouch *_contact;
    NSTimer *_modeTimer;
    CSPaintSplashDisplayClock *_displayClock;
    __weak UIScreen *_lastScreen;
    cs_ios::SurfaceActivity _surfaceActivity;
    dispatch_queue_t _bridge;
    std::unique_ptr<cs_ios::PaintSplashDisplay> _display;
    CSScaleState _scale;
    CSScaleObservation _lastObservation;
    uint32_t _drawableW,_drawableH,_screenHz;
    double _contentAspect;
    double _lastBudgetSample,_lastFullObservation;
    BOOL _prepared,_rendererStarted,_surfaceActive,_gamePadReady;
    BOOL _bridgeLayoutInFlight,_layoutDirty,_geometryDirty,_confirmedMode,_lastRequestedMode;
    uint64_t _geometryGeneration;
    unsigned _requestedFPS;
    csios::VideoRequestGate _videoGate;
}
+ (Class)layerClass{return [CAMetalLayer class];}
- (instancetype)initWithFrame:(CGRect)frame{
    self=[super initWithFrame:frame];
    if(self)[self initializeSurface];
    return self;
}
- (instancetype)initWithCoder:(NSCoder*)coder{
    self=[super initWithCoder:coder];
    if(self)[self initializeSurface];
    return self;
}
- (void)initializeSurface{
    self.opaque=YES;self.backgroundColor=UIColor.blackColor;
    self.multipleTouchEnabled=YES;
    CAMetalLayer *layer=(CAMetalLayer*)self.layer;
    layer.opaque=YES;layer.presentsWithTransaction=NO;
    if(@available(iOS 11.0,*))layer.allowsNextDrawableTimeout=YES;
    // MoltenVK assigns the layer's device, pixel format and drawable usage.
    _curtain=[[UIView alloc] initWithFrame:self.bounds];_curtain.backgroundColor=UIColor.blackColor;
    _curtain.userInteractionEnabled=NO;[self addSubview:_curtain];
    _display=std::make_unique<cs_ios::PaintSplashDisplay>(kLogicalWidth,kLogicalHeight);
    cs_scale_init(&_scale,CSScaleAuto);
    _bridge=dispatch_queue_create("PaintSplash.iOS.display",DISPATCH_QUEUE_SERIAL);
    _displayClock=[CSPaintSplashDisplayClock new];
    _surfaceActive=NO;_requestedFPS=30;
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(memoryWarning:) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(thermalChanged:) name:NSProcessInfoThermalStateDidChangeNotification object:nil];
}
- (BOOL)isGamePadReady{return _gamePadReady;}
- (void)syncReady{
    BOOL now=_prepared&&_rendererStarted&&_surfaceActive&&_confirmedMode&&
        !_geometryDirty&&!_layoutDirty&&!_bridgeLayoutInFlight&&_drawableW&&_drawableH&&
        std::isfinite(_contentAspect)&&_contentAspect>0&&self.window!=nil;
    if(now!=_gamePadReady){
        _gamePadReady=now;_curtain.hidden=now;
        if(!now)[self cancelStylus];
        if(self.onGamePadReadyChanged)self.onGamePadReadyChanged(now);
    } else _curtain.hidden=now;
}
- (void)didMoveToWindow{
    [super didMoveToWindow];
    _surfaceActivity.windowChanged(self.window!=nil);
    ++_geometryGeneration;_geometryDirty=YES;_layoutDirty=YES;
    // Cover immediately; the old view extent cannot authorize a new window.
    [self reconcileSurfaceActivity];
    [self setNeedsLayout];
}
- (void)layoutSubviews{
    [super layoutSubviews];_curtain.frame=self.bounds;
    UIScreen* screen=self.window.screen;
    CGFloat scale=screen?screen.scale:self.traitCollection.displayScale;
    const double w=std::round(self.bounds.size.width*scale),h=std::round(self.bounds.size.height*scale);
    const bool valid=std::isfinite(w)&&std::isfinite(h)&&w>=1&&h>=1&&w<65536&&h<65536;
    const bool wasPending=_surfaceActivity.needsLayout();
    _surfaceActivity.confirmLayout(screen&&valid);
    const bool freshAttachment=wasPending&&_surfaceActivity.hasConfirmedLayout();
    uint32_t dw=valid?(uint32_t)w:0,dh=valid?(uint32_t)h:0;
    // A temporarily absent window/screen must not replace the last genuine
    // refresh observation; reattaching to a 60Hz display after 120Hz still
    // needs a real renderer cadence change.
    const uint32_t hz=screen?screenRate(screen):(_screenHz?_screenHz:60u);
    const auto screenChange=cs_ios::screenTransition(screen&&screen!=_lastScreen,_screenHz,hz);
    if(screen)_lastScreen=screen;
    if(dw!=_drawableW||dh!=_drawableH||screenChange.replaceTimeline||freshAttachment){
        [self cancelStylus];_drawableW=dw;_drawableH=dh;_screenHz=hz;
        ++_geometryGeneration;_geometryDirty=YES;_layoutDirty=YES;
        CAMetalLayer* layer=(CAMetalLayer*)self.layer;
        if(valid){
            self.contentScaleFactor=scale;
            layer.drawableSize=CGSizeMake(w,h);
        }
        if(_prepared){
            cs_ios_native_geometry(dw,dh,hz);
            cs_ios_native_covered(!_surfaceActive||!valid);
        }
        [self syncReady];
    }
    // Publish fresh geometry before authorizing native drawable/clock work.
    // This also resumes a same-size reattachment without any app callback.
    [self reconcileSurfaceActivity];
    [self flushLayout];
    if(screen&&_rendererStarted&&screenChange.replaceTimeline){
        _videoGate.reset();
        // A same-rate new UIScreen still owns a different CADisplayLink
        // timeline. Only actual Hz changes alter the renderer multiplier.
        if(_surfaceActive)[_displayClock applyPresentationFPS:_requestedFPS screen:screen];
        if(screenChange.changeCadence){
            const auto policy=csios::plan(_requestedFPS,hz);
            dispatch_async(_bridge,^{gfx::request_builtin_frame_generation(static_cast<int>(policy.builtinMultiplier));});
            if(self.onScreenRateChanged)self.onScreenRateChanged(hz);
        }
    }
}
- (BOOL)prepareForNativeBoot:(NSError**)error{
    NSAssert(NSThread.isMainThread,@"Prepare the GamePad view on main.");
    if(_prepared)return YES;
    _surfaceActivity.setWindowAttached(self.window!=nil);
    [self reconcileSurfaceActivity];
    [self setNeedsLayout];
    [self layoutIfNeeded];
    if(!self.window || !_surfaceActivity.hasConfirmedLayout() || !_drawableW || !_drawableH){
        if(error)*error=[NSError errorWithDomain:@"PaintSplash.iOS.Window" code:2 userInfo:@{NSLocalizedDescriptionKey:@"GamePad view is not attached or not laid out."}];
        return NO;
    }
    if(!cs_ios_native_prepare((CAMetalLayer*)self.layer,_drawableW,_drawableH,_screenHz,error))return NO;
    // Upstream desktop path likewise installs its window before boot_runtime.
    _display->configureBeforeBoot();
    _display->setDrawableExtent(_drawableW,_drawableH);
    _display->applyInternalScale(100);
    cs_ios_native_attach_before_boot();
    cs_ios_native_covered(!_surfaceActive);
    _prepared=YES;
    [self syncReady];
    return YES;
}
- (void)rendererDidStart{
    NSAssert(NSThread.isMainThread,@"Renderer notification belongs on main.");
    if(!_prepared||_rendererStarted)return;
    _rendererStarted=YES;_geometryDirty=YES;_layoutDirty=YES;
    _videoGate.reset();cs_ios_perf_set_active(_surfaceActive);
    [_displayClock applyPresentationFPS:_requestedFPS screen:self.window.screen];
    if(_surfaceActive)[_displayClock start];
    __weak CSIOSGamePadView *weakSelf=self;
    _modeTimer=[NSTimer timerWithTimeInterval:1.0/30.0 repeats:YES block:^(NSTimer* timer){
        (void)timer;[weakSelf pollTitleMode];
    }];
    [NSRunLoop.mainRunLoop addTimer:_modeTimer forMode:NSRunLoopCommonModes];
    [self pollTitleMode];
}
- (void)pollTitleMode{
    if(!_rendererStarted||!_surfaceActive)return;
    BOOL actual=(game_state::now() & game_state::kOffTv)!=0;
    const double aspect=actual?(double)gfx::drc_picture_aspect():0.0;
    if(!std::isfinite(aspect)||aspect<=0){
        if(_contentAspect>0)[self cancelStylus];
        _contentAspect=0;
    }else if(!(_contentAspect>0)||std::abs(aspect-_contentAspect)>0.0001){
        // Guest can change the DRC image extent or visible aspect independently
        // of a UIKit resize (e.g. 854/864 logical widths). Do not convert a held
        // touch into an accidental swipe as the content rectangle changes.
        [self cancelStylus];_contentAspect=aspect;
        cs_ps_input_cursor_aspect(aspect);
    }
    if(actual!=_lastRequestedMode||actual!=_confirmedMode){
        _layoutDirty=YES;_lastRequestedMode=actual;
        if(!actual){_confirmedMode=NO;[self syncReady];}
    }
    [self syncReady];
    [self flushLayout];
#if defined(CS_IOS_RENDER_TELEMETRY)
    [self pollResourceBudget];
#endif
}
#if defined(CS_IOS_RENDER_TELEMETRY)
- (void)pollResourceBudget {
    if(!_gamePadReady||!_surfaceActive)return;
    const double t=CACurrentMediaTime();
    const double elapsed=_lastBudgetSample>0?t-_lastBudgetSample:1;
    if(elapsed<1||(_lastFullObservation>0&&t-_lastFullObservation<2.5))return;
    _lastBudgetSample=t;
    CSIOSRenderBudget budget{};
    cs_ios_render_budget_read(&budget);
    CSScaleObservation observation{};
    observation.logicalW=kLogicalWidth;observation.logicalH=kLogicalHeight;
    if(budget.fresh){
        observation.maxTextureDimension=budget.maxTextureDimension;
        observation.bytesForOneXTargets=budget.conservativeOneXBytes;
        observation.extraGPUBytesBudget=budget.extraGPUBytesBudget;
    }
    observation.loading=(game_state::now()&game_state::kFading)!=0;
    // Actual allocation and OS headroom only: this is never passed off as
    // measured GPU busy or displayed cadence. Manual quality can use safety
    // limits; Auto keeps conservative baseline absent full renderer metrics.
    observation.statsValid=false;
    [self observeRenderScale:observation elapsed:elapsed];
}
#endif
- (void)flushLayout{
    if(!_prepared||!_rendererStarted||!_surfaceActive||_bridgeLayoutInFlight||
       (!_layoutDirty&&!_geometryDirty))return;
    const BOOL geometryChange=_geometryDirty;
    const uint64_t gen=_geometryGeneration;
    const uint32_t w=_drawableW,h=_drawableH;
    if(!w||!h){[self syncReady];return;}
    _layoutDirty=NO;_geometryDirty=NO;_bridgeLayoutInFlight=YES;
    [self syncReady];
    // Upstream set_window/layout can wait for renderer. Never synchronously
    // wait for that from UIKit, because MoltenVK may need the main run loop.
    dispatch_async(_bridge,^{
        if(geometryChange){
            self->_display->setDrawableExtent(w,h);
            cs_ios_native_resize_on_bridge();
        }
        BOOL actual=self->_display->refreshLayout();
        dispatch_async(dispatch_get_main_queue(),^{
            self->_bridgeLayoutInFlight=NO;
            if(self->_rendererStarted&&gen==self->_geometryGeneration)self->_confirmedMode=actual;
            else self->_confirmedMode=NO;
            [self syncReady];
            [self pollTitleMode];
        });
    });
}
- (void)setSurfaceActive:(BOOL)active{
    NSAssert(NSThread.isMainThread,@"Surface lifecycle belongs on main.");
    _surfaceActivity.setHostActive(active);
    _surfaceActivity.setWindowAttached(self.window!=nil);
    [self reconcileSurfaceActivity];
}
- (void)reconcileSurfaceActivity{
    const BOOL active=_surfaceActivity.active();
    if(_surfaceActive==active)return;
    _surfaceActive=active;
    _videoGate.reset();cs_ios_perf_set_active(active&&_rendererStarted);
    if(_prepared)cs_ios_native_covered(!active||!_drawableW||!_drawableH);
    if(!active){
        [self cancelStylus];[_displayClock stop];_confirmedMode=NO;_contentAspect=0;
    }else if(_rendererStarted){
        _geometryDirty=YES;_layoutDirty=YES;
        [_displayClock applyPresentationFPS:_requestedFPS screen:self.window.screen];
        [_displayClock start];[self pollTitleMode];
    }
    [self syncReady];
}
- (void)cancelStylus{
    _contact=nil;
    cs_ps_input_cancel_touch();
}
- (void)detachSurfaceAfterQuiescence:(void (^)(void))completion{
    NSAssert(NSThread.isMainThread,@"Surface detach begins on main.");
    [self setSurfaceActive:NO];[_modeTimer invalidate];_modeTimer=nil;
    _rendererStarted=NO;_confirmedMode=NO;_prepared=NO;
    _videoGate.reset();cs_ios_perf_set_active(false);
    [self syncReady];
    dispatch_async(_bridge,^{
        cs_ios_native_detach_on_bridge();
        dispatch_async(dispatch_get_main_queue(),^{if(completion)completion();});
    });
}
- (CGRect)contentRect{
    if(!self.gamePadReady)return CGRectNull;
    // Fail closed during a native surface-mode/aspect transition even before
    // the next observation timer tick has processed it.
    if(!(game_state::now() & game_state::kOffTv))return CGRectNull;
    const double currentAspect=gfx::drc_picture_aspect();
    const double aspect=_contentAspect;
    if(!std::isfinite(currentAspect)||!std::isfinite(aspect)||aspect<=0||
       std::abs(currentAspect-aspect)>0.0001||!_drawableW||!_drawableH)return CGRectNull;
    const double fw=std::min((double)_drawableW,_drawableH*aspect),fh=fw/aspect;
    const CGRect b=self.bounds;
    return CGRectMake(b.origin.x+((double)_drawableW-fw)/2/_drawableW*b.size.width,
                      b.origin.y+((double)_drawableH-fh)/2/_drawableH*b.size.height,
                      fw/_drawableW*b.size.width,fh/_drawableH*b.size.height);
}
- (BOOL)mapLocalPoint:(CGPoint)p toGamePadNormalizedX:(float*)x y:(float*)y{
    CGRect r=[self contentRect];
    if(!x||!y||CGRectIsNull(r)||r.size.width<=0||r.size.height<=0||
       !std::isfinite(p.x)||!std::isfinite(p.y))return NO;
    const double u=(p.x-r.origin.x)/r.size.width,v=(p.y-r.origin.y)/r.size.height;
    if(u<0||u>=1||v<0||v>=1)return NO;
    *x=(float)u;*y=(float)v;return YES;
}
- (BOOL)mapNormalizedGamePadX:(float)x y:(float)y toLocalPoint:(CGPoint*)p{
    CGRect r=[self contentRect];
    if(!p||CGRectIsNull(r)||!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1)return NO;
    *p=CGPointMake(r.origin.x+r.size.width*x,r.origin.y+r.size.height*y);
    return YES;
}
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event{
    if(_contact)return;
    for(UITouch *t in touches){
        float x,y;
        if([self mapLocalPoint:[t locationInView:self] toGamePadNormalizedX:&x y:&y]){
            _contact=t;cs_ps_input_cursor_aspect(gfx::drc_picture_aspect());
            cs_ps_input_touch_normalized(true,x,y);
            if(self.onDirectStylusActive)self.onDirectStylusActive();
            break;
        }
    }
}
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event{
    if(!_contact||![touches containsObject:_contact])return;
    float x,y;if([self mapLocalPoint:[_contact locationInView:self] toGamePadNormalizedX:&x y:&y])
        cs_ps_input_touch_normalized(true,x,y);
    else [self cancelStylus];
}
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event{
    if(_contact&&[touches containsObject:_contact]){
        _contact=nil;cs_ps_input_touch_normalized(false,0,0);
    }
}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event{
    if(_contact&&[touches containsObject:_contact])[self cancelStylus];
}
- (void)queueVerifiedTitleVideoConfiguration:(const csios::TitleVideoConfiguration&)config{
    auto requested=config; // copy away from caller's title-menu action lifetime
    dispatch_async(dispatch_get_main_queue(),^{
        if(!self->_rendererStarted||!csios::validFPS(requested.stored.fps)||!csios::validScale(requested.stored.gamePadPercent))return;
        auto actual=requested;
        actual.presentation=csios::plan(actual.stored.fps,self->_screenHz);
        if(!self->_videoGate.accept(actual.stored.fps,actual.stored.gamePadPercent,
                                    self->_screenHz,actual.presentation.builtinMultiplier))return;
        cs_ios_settings_trace("video-request",actual.stored.fps,0,actual.stored.gamePadPercent);
        self->_requestedFPS=actual.stored.fps;
        [self->_displayClock applyPresentationFPS:actual.stored.fps screen:self.window.screen];
        dispatch_async(self->_bridge,^{
            csios::PaintSplashTitleRenderer target(self->_scale,*self->_display);
            target.queue(actual,nullptr,nullptr);
        });
    });
}
- (void)observeRenderScale:(const CSScaleObservation&)observation elapsed:(double)seconds{
    auto captured=observation;
    dispatch_async(dispatch_get_main_queue(),^{
        if(!self->_rendererStarted)return;
        auto sample=captured;
        if(sample.statsValid)self->_lastFullObservation=CACurrentMediaTime();
        CGRect area=[self contentRect];
        if(!CGRectIsNull(area)&&self.bounds.size.width>0&&self.bounds.size.height>0){
            sample.visibleW=(uint32_t)std::floor(area.size.width/self.bounds.size.width*self->_drawableW);
            sample.visibleH=(uint32_t)std::floor(area.size.height/self.bounds.size.height*self->_drawableH);
        } else {sample.visibleW=sample.visibleH=0;sample.loading=true;}
        sample.thermal=thermal(NSProcessInfo.processInfo.thermalState);
        // Both DRC and hidden TV-shaped targets are scaled by the binding; cut-
        // full scenes may allocate a 864*1.5 target relative to the preference.
        // Translate the hardware max into a conservative DRC-relative limit.
        if(sample.maxTextureDimension&&sample.logicalW)
            sample.maxTextureDimension=std::min(sample.maxTextureDimension,
                (uint32_t)(((uint64_t)sample.maxTextureDimension*sample.logicalW)/1296u));
        auto measured=sample;
        dispatch_async(self->_bridge,^{
            self->_lastObservation=measured;
            csios::PaintSplashTitleRenderer target(self->_scale,*self->_display);
            const unsigned applied=target.updateScale(measured,seconds);
#if defined(CS_IOS_RENDER_TELEMETRY)
            cs_ios_render_budget_set_policy_scale(applied);
#endif
            static unsigned lastApplied=0;
            if(applied!=lastApplied){lastApplied=applied;cs_ios_settings_trace("video-applied",0,measured.statsValid?1:0,applied);}
        });
    });
}
- (void)memoryWarning:(NSNotification*)notification{
    (void)notification;
    cs_ios_settings_trace("memory-warning",0,0,0);
    dispatch_async(dispatch_get_main_queue(),^{
        if(!self->_rendererStarted)return;
        gfx::trim_memory(); // existing any-thread idle-pipeline eviction request
        dispatch_async(self->_bridge,^{
            auto urgent=self->_lastObservation;urgent.memoryWarning=true;
            csios::PaintSplashTitleRenderer target(self->_scale,*self->_display);
#if defined(CS_IOS_RENDER_TELEMETRY)
            cs_ios_render_budget_set_policy_scale(target.updateScale(urgent,0));
#else
            target.updateScale(urgent,0);
#endif
        });
    });
}
- (void)thermalChanged:(NSNotification*)notification{
    (void)notification;
    dispatch_async(dispatch_get_main_queue(),^{
        if(!self->_rendererStarted)return;
        const auto t=thermal(NSProcessInfo.processInfo.thermalState);
        cs_ios_settings_trace("thermal-state",static_cast<unsigned>(t),0,0);
        dispatch_async(self->_bridge,^{
            auto urgent=self->_lastObservation;urgent.thermal=t;
            csios::PaintSplashTitleRenderer target(self->_scale,*self->_display);
#if defined(CS_IOS_RENDER_TELEMETRY)
            cs_ios_render_budget_set_policy_scale(target.updateScale(urgent,0));
#else
            target.updateScale(urgent,0);
#endif
        });
    });
}
- (void)dealloc{
    [_modeTimer invalidate];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    // The runtime owner must have done explicit renderer quiescence/detach.
}
@end

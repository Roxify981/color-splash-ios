#ifndef CS_PAINTSPLASH_DISPLAY_HPP
#define CS_PAINTSPLASH_DISPLAY_HPP
// A small, untested platform binding to Paint Splash's public runtime headers.
// Consumer must add the upstream runtime/src include search path.
// The upstream project is MPL-2.0; retain its file-level notices.
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "one_picture.h"
#include "game_state.h"
#include "vk/vk_window.h"
#include "CSRenderScale.h"
#include "CSViewport.h"

namespace cs_ios {
class PaintSplashDisplay {
    uint32_t logicalW_,logicalH_,width_=0,height_=0;
    bool modeConfirmed_=false;
    unsigned appliedScale_=0;
    int presentationFPS_=0;
public:
    PaintSplashDisplay(uint32_t gw,uint32_t gh) : logicalW_(gw),logicalH_(gh) {}
    // Call before boot_runtime/start_game_thread. No public screen-mode setter.
    void configureBeforeBoot() {
        one_picture::want(true);
        gfx::set_backdrop_tv(false);
        gfx::set_drc_shape(0);
        gfx::set_drc_spread(0,false); // no extended/spread mode
    }
    // Call on the serial UIKit bridge; upstream methods may lock or wait for its
    // own renderer, so the final host must hand off to a responsive helper
    // where necessary. Do not permit a separate DRC window.
    void setDrawableExtent(uint32_t w,uint32_t h) {
        width_=w;height_=h;
        gfx::set_drc_physical(w,h);
        // Renderer may need both classes of guest-format internal targets for
        // a game effect; giving physical dimensions does not create a TV view.
        gfx::set_tv_physical(w,h);
        refreshLayout();
    }
    // Update after game_state::now() / serialized listener notification.
    // Keep UI surface covered until true; never fallback to a TV frame.
    bool refreshLayout() {
        modeConfirmed_=(game_state::now() & game_state::kOffTv)!=0;
        gfx::set_layout(gfx::ScreenRect{0,0,-1,-1},
             gfx::ScreenRect{0,0,(float)width_,(float)height_},true,modeConfirmed_);
        return modeConfirmed_;
    }
    bool canRouteStylus() const noexcept { return modeConfirmed_ && width_ && height_; }
    bool mapTouch(double viewW,double viewH,double x,double y,float &nx,float &ny) const {
        if(!canRouteStylus() || !std::isfinite(viewW) || !std::isfinite(viewH) ||
           viewW<=0 || viewH<=0 || !std::isfinite(x) || !std::isfinite(y)) return false;
        // Vulkan backend may change the content aspect at runtime; keep touch
        // normalized to the same aspect, not the scaled render target pixels.
        const double aspect=gfx::drc_picture_aspect();
        if(!std::isfinite(aspect) || aspect<=0) return false;
        const double fitW=std::min(static_cast<double>(width_),height_*aspect);
        const double fitH=fitW/aspect;
        if(fitW<=0 || fitH<=0)return false;
        const double u=(x/viewW*width_-(width_-fitW)*0.5)/fitW;
        const double v=(y/viewH*height_-(height_-fitH)*0.5)/fitH;
        if(u<0 || v<0 || u>=1 || v>=1)return false;
        nx=static_cast<float>(u);
        ny=static_cast<float>(v);
        return true;
    }
    // Pass policy output, not raw slider values. The observation budget for
    // CSRenderScale must include both DRC- and TV-shaped internal target chains,
    // plus extra allocation required during cut-full special cases.
    void applyInternalScale(unsigned percent) {
        CSRenderSize size;
        if(!cs_scaled_size(logicalW_,logicalH_,percent,&size) || appliedScale_==percent)return;
        gfx::set_drc_resolution_scale(percent/100.0f);
        // Some title effects use TV-shaped internal surfaces even with no TV.
        // This changes real render target allocation, not outputs or guest time.
        gfx::set_resolution_scale(percent/100.0f);
        appliedScale_=percent;
    }
    // Upstream owns authoritative native simulation pacing and reprojection.
    // 120 mode means 4x output from the title's 30Hz native render path. No
    // calls to real60 toggles, and no additional fixed-step guest scheduler.
    void choosePresentationFPS(int fps, uint32_t screenMaxFPS) {
        // Vsync/device rate is still OS-managed and cannot be guaranteed.
        int selected=fps==120 && screenMaxFPS>=120 ? 120 :
            fps>=60 && screenMaxFPS>=60 ? 60 : 30;
        if(selected==presentationFPS_)return;
        gfx::request_builtin_frame_generation(selected==120 ? 4 : selected==60 ? 2 : 0);
        presentationFPS_=selected;
    }
};
} // namespace cs_ios
#endif

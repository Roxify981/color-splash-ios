#pragma once
#include <algorithm>
#include <cstdint>

namespace cs_ios {
// Host activation is requested independently of UIKit view attachment. A view
// can temporarily leave and rejoin a window without an application lifecycle
// callback (e.g. iPad scene/layout changes).
class SurfaceActivity {
    bool hostActive_=true,attached_=false,layoutConfirmed_=false;
public:
    void setHostActive(bool value) noexcept { hostActive_=value; }
    void setWindowAttached(bool value) noexcept {
        if(attached_!=value){attached_=value;layoutConfirmed_=false;}
    }
    // didMoveToWindow may also move directly between two nonnil windows.
    // The previously measured drawable cannot authorize this new attachment.
    void windowChanged(bool attached) noexcept {
        attached_=attached;layoutConfirmed_=false;
    }
    // Called only from the actual UIKit layout, after obtaining its geometry.
    void confirmLayout(bool positiveGeometry) noexcept {
        layoutConfirmed_=attached_&&positiveGeometry;
    }
    bool hasConfirmedLayout() const noexcept { return attached_&&layoutConfirmed_; }
    bool needsLayout() const noexcept { return attached_&&!layoutConfirmed_; }
    bool active() const noexcept { return hostActive_&&hasConfirmedLayout(); }
};

constexpr uint64_t packWindowExtent(uint32_t w,uint32_t h) noexcept {
    return w&&h&&w<65536u&&h<65536u ? (static_cast<uint64_t>(w)<<32)|h : 0;
}
struct PixelExtent {uint32_t width,height;};
constexpr PixelExtent selectSwapchainExtent(uint64_t requested,PixelExtent current,
                                            PixelExtent minimum,PixelExtent maximum) noexcept {
    // A detached/minimized/invalid UIKit surface has no drawable. Never
    // convert zero geometry to a positive minimum or retained Vulkan extent.
    if(!requested)return {0,0};
    if(current.width!=UINT32_MAX||current.height!=UINT32_MAX){
        if(!current.width||!current.height||current.width==UINT32_MAX||current.height==UINT32_MAX)return {0,0};
        return current;
    }
    if(!maximum.width||!maximum.height||minimum.width>maximum.width||minimum.height>maximum.height)return {0,0};
    return {std::clamp(static_cast<uint32_t>(requested>>32),minimum.width,maximum.width),
            std::clamp(static_cast<uint32_t>(requested&UINT32_MAX),minimum.height,maximum.height)};
}

// Screen identity is meaningful independently of refresh-rate changes.
struct ScreenTransition {
    bool replaceTimeline,changeCadence;
};
constexpr ScreenTransition screenTransition(bool differentScreen,unsigned previousHz,unsigned currentHz) noexcept {
    const bool differentRate=previousHz!=currentHz;
    return {differentScreen||differentRate,differentRate};
}
}

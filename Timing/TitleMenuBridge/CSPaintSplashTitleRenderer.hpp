#pragma once
#include "CSTitleVideoSettings.hpp"
#include "CSPaintSplashDisplay.hpp"

// Display adapter includes the actual upstream vk/vk_window.h header at build.
// Nothing here touches guest simulation pacing or visible TV output.
namespace csios {
using PostDisplayHint = void (*)(void* context, unsigned preferredFPS) noexcept;
class PaintSplashTitleRenderer final {
    CSScaleState& scale_;
    cs_ios::PaintSplashDisplay& display_;
public:
    PaintSplashTitleRenderer(CSScaleState& scale, cs_ios::PaintSplashDisplay& display) noexcept
        : scale_(scale),display_(display) {}
    // Invoke on serial display/render bridge. Requested quality is not an
    // allocation. Preserve cooldown/pressure state from the existing policy.
    void queue(const TitleVideoConfiguration& state, PostDisplayHint post,
               void* context) noexcept {
        const unsigned choice = state.stored.gamePadPercent;
        if (validScale(choice)) scale_.choice=static_cast<CSScaleChoice>(choice);
        gfx::request_builtin_frame_generation(
            static_cast<int>(state.presentation.builtinMultiplier));
        // Callback must marshal onto the iOS main queue; no external step clock.
        if(post) post(context,state.stored.fps);
    }
    // Call with measured backend observations. The display layer applies only
    // the effective checked result, not raw Auto (0) or a ceiling-bypassing value.
    unsigned updateScale(const CSScaleObservation& observation,double seconds) {
        const unsigned effective=cs_scale_update(&scale_,observation,seconds);
        display_.applyInternalScale(effective);
        return effective;
    }
};
} // namespace csios

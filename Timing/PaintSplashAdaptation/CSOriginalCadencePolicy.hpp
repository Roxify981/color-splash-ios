#pragma once
#include <algorithm>

namespace csios {
// Paint Splash has a guest-owned 59.94Hz virtual VSync and a native graphics
// cadence of ~30 fps with Native60 disabled. Do not rewrite its guest clock.
struct PresentationPolicy {
    unsigned preference;
    unsigned hintedHz;
    unsigned builtinMultiplier; // 0 off; 2 or 4 request upstream reprojection
};
constexpr unsigned sanitizeFPS(unsigned fps) {
    return fps == 60 || fps == 120 ? fps : 30;
}
constexpr PresentationPolicy plan(unsigned preference, unsigned maxScreenHz) {
    const unsigned wanted = sanitizeFPS(preference);
    const unsigned limit = std::min(wanted, maxScreenHz ? maxScreenHz : 60u);
    const unsigned multiplier = limit > 60 ? 4u : limit > 30 ? 2u : 0u;
    return {wanted, limit, multiplier};
}
}

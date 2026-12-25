// Actual shipping host bridge test, with the pinned public input.h.
#include "CSPaintInput.h"
#include "input.h"
#include <cassert>
using namespace input;

int main() {
    cs_ps_input_enable(true);
    cs_ps_input_enable_mapped(true);
    // Screenshot labels use current default host action IDs. Assert exact
    // VPAD bits, without hardcoding keyboard usage into native runtime.
    struct Key { unsigned action; uint32_t vpad; };
    // K=Back(B), X=Enemies(ZR), U=Sort(Y), I=Card name(X), Up=Card Ready(Up).
    constexpr Key keys[]={{1,kB},{7,kZR},{3,kY},{2,kX},{10,kUp}};
    for(auto key:keys) {
        const uint32_t mask=1u<<key.action;
        cs_ps_input_mask(mask);
        assert(read().buttons==key.vpad && held(key.vpad));
        cs_ps_input_mask(0);
        assert(!read().buttons && !held(key.vpad));
        cs_ps_input_mask(mask);cs_ps_input_mask(0);
        assert(read().buttons==key.vpad && !held(key.vpad)); // short press
        assert(!read().buttons);
        // Hardware and actual touch continue to share a single PadState.
        cs_ps_input_touch_pixel(true,120,80,854,480);
        cs_ps_input_mask(mask);
        auto pad=read();assert(pad.buttons==key.vpad && pad.touch);
        cs_ps_input_mask(0);cs_ps_input_touch_pixel(false,0,0,0,0);
        pad=read();assert(!pad.buttons && !pad.touch);
    }
    // Existing title remap-capture gate must still reject mapped input and
    // clear old pending taps without suppressing direct touch.
    cs_ps_input_mask(1u<<7);cs_ps_input_mask(0);
    cs_ps_input_enable_mapped(false);
    cs_ps_input_touch_pixel(true,100,100,854,480);
    cs_ps_input_mask(1u<<7);
    auto pad=read();assert(!pad.buttons && pad.touch);
    cs_ps_input_enable_mapped(true);
    pad=read();assert(!pad.buttons && pad.touch);
    cs_ps_input_cancel_touch();assert(!read().touch);
    cs_ps_input_enable(false);
}

// Portable end-to-end link between the input bridge and single-pointer arbiter.
// The include path for the resolved upstream input interface is not bundled.
#include "CSPaintInput.h"
#include "input.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <initializer_list>
static constexpr uint32_t bit(unsigned n) { return 1u<<n; }
int main() {
    cs_ps_input_enable(true); cs_ps_input_clear();
    cs_ps_input_cursor_aspect(854./480);
    float x,y;
    cs_ps_input_cursor_position(&x,&y);
    for (auto direction : {24u,25u,26u,27u}) {
        const float ox=x, oy=y;
        cs_ps_input_mask(bit(direction)); cs_ps_input_heartbeat(.03); cs_ps_input_cursor_position(&x,&y);
        if (direction==24) assert(y<oy);
        if (direction==25) assert(y>oy);
        if (direction==26) assert(x<ox);
        if (direction==27) assert(x>ox);
        assert(!input::read().touch); // moving alone never fires stylus
    }
    cs_ps_input_mask(bit(28)|bit(0)); // virtual stylus down + physical mapped button
    auto s=input::read(); assert(s.touch && (s.buttons & input::kA) && std::abs(s.tx-x)<.001f);
    cs_ps_input_mask(bit(28)|bit(27)|bit(0)); cs_ps_input_heartbeat(.06);
    s=input::read(); assert(s.touch && s.tx>x); // hold+move is a drag
    cs_ps_input_touch_pixel(true,0,479,854,480);
    assert(!input::read().touch); // release before handoff
    s=input::read(); assert(s.touch && s.tx<.01f && s.ty>.99f && (s.buttons&input::kA));
    cs_ps_input_mask(0); // disconnect all hardware; direct stylus still down
    s=input::read(); assert(s.touch && s.ty>.99f && !s.buttons);
    cs_ps_input_touch_pixel(false,0,0,0,0); assert(!input::read().touch);
    cs_ps_input_mask(bit(28)); cs_ps_input_mask(0); assert(input::read().touch && !input::read().touch);
    cs_ps_input_touch_pixel(true,854,479,854,480); assert(!input::read().touch);
    cs_ps_input_enable(false); assert(!input::read().touch);
}

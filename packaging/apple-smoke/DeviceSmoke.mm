// Compile/link probe only. No app bundle, game, title launcher or runtime input.
#include "CSViewport.h"
#include "CSPointerArbiter.h"
#include "CSRenderScale.h"
#include "CSPaintInput.h"
#import "CSGamePadMetalSurface.h"
#import "CSGamePadTouchSurface.h"
#import "CSPaintSplashDisplayClock.h"
#include "input.h"

int main() {
    CSViewport fit{};
    cs_ps_input_clear();
    auto state = input::read();
    // Link the actual Obj-C classes rather than stubbing them.
    Class classes[] = { [CSGamePadMetalSurface class], [CSGamePadTouchSurface class],
                        [CSPaintSplashDisplayClock class] };
    return cs_fit(1,1,1,1,&fit) && classes[0] && classes[1] && classes[2] &&
        state.buttons == 0 ? 0 : 1;
}

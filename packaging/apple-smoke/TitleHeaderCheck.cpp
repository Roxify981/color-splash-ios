// No fake runtime symbols. Check the real upstream interface in a device object;
// final title linker remains a separate stage once the true engine is present.
#include "CSPaintSplashTitleRenderer.hpp"
#include "CSTitleModActions.hpp"
#include "CSAutoModPolicy.hpp"
#include "ColorSplashHost.hpp"
void cs_compile_title_display_seam(cs_ios::PaintSplashDisplay &display,
                                   csios::PaintSplashTitleRenderer &renderer,
                                   const csios::TitleVideoConfiguration &state,
                                   const CSScaleObservation &observation) {
    display.configureBeforeBoot();
    display.setDrawableExtent(640, 480);
    (void)display.refreshLayout();
    renderer.queue(state, nullptr, nullptr);
    (void)renderer.updateScale(observation, 1.0);
}

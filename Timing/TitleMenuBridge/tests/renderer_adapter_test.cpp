// Real public upstream declarations with recording definitions, not gameplay.
#include "../CSPaintSplashTitleRenderer.hpp"
#include <cassert>
#include <cstdio>
static float drcScale=-1, internalScale=-1;
static int multiplier=-1;
static unsigned hint=0;
namespace gfx {
void set_drc_resolution_scale(float f) { drcScale=f; }
void set_resolution_scale(float f) { internalScale=f; }
void request_builtin_frame_generation(int n) { multiplier=n; }
}
static void recordHint(void* value, unsigned fps) noexcept {
    *static_cast<unsigned*>(value)=fps;
}
int main() {
    CSScaleState scale; cs_scale_init(&scale,CSScaleOne);
    cs_ios::PaintSplashDisplay display(854,480);
    csios::PaintSplashTitleRenderer settings(scale,display);
    csios::TitleVideoConfiguration state{{120,300},csios::plan(120,60)};
    settings.queue(state,recordHint,&hint);
    assert(scale.choice==CSScaleThree && drcScale==-1 && multiplier==2 && hint==120);
    CSScaleObservation o{};
    o.logicalW=854;o.logicalH=480;o.visibleW=2000;o.visibleH=1200;
    o.maxTextureDimension=8192;o.bytesForOneXTargets=10'000'000;
    o.extraGPUBytesBudget=0; // no extra allocation permitted
    o.statsValid=true;o.gpuBusyFraction=.30;o.deadlineMissFraction=0;
    assert(settings.updateScale(o,1)==100);
    assert(drcScale==1.0f && internalScale==1.0f);
    o.extraGPUBytesBudget=100'000'000;
    assert(settings.updateScale(o,1)==300 && drcScale==3.0f);
    o.memoryWarning=true;assert(settings.updateScale(o,1)==100);
    o.memoryWarning=false;
    state.stored.gamePadPercent=0; settings.queue(state,recordHint,&hint);
    assert(scale.choice==CSScaleAuto && scale.cooldown>0);
    assert(settings.updateScale(o,1)==100 && drcScale==1.0f);
    puts("PASS: title settings queue; memory cap limits requested 3x; auto respects cooldown and never allocates at zero");
}

#include "CSRenderScale.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
static unsigned simulate(CSScaleState* s,CSScaleObservation o,unsigned seconds){unsigned x=0;for(unsigned i=0;i<seconds;i++)x=cs_scale_update(s,o,1);return x;}
int main(void){
    CSScaleState state;cs_scale_init(&state,CSScaleAuto);
    CSScaleObservation o={854,480,2560,1440,4096,40000000,250000000,true,.4,.0,false,false,CSThermalNominal};
    assert(simulate(&state,o,4)==100);
    assert(simulate(&state,o,1)==125);
    assert(simulate(&state,o,10)==150);
    assert(simulate(&state,o,10)==200);
    assert(simulate(&state,o,10)==250);
    assert(simulate(&state,o,100)==250);
    CSRenderSize r;
    assert(cs_scaled_size(854,480,250,&r)&&r.width==2135&&r.height==1200);
    assert(!cs_scaled_size(UINT32_MAX,480,300,&r));
    assert(!cs_scaled_size(854,480,99,&r));
    o.deadlineMissFraction=.15; assert(simulate(&state,o,1)==200);
    o.deadlineMissFraction=0; o.loading=true; assert(simulate(&state,o,100)==200);
    o.loading=false;o.memoryWarning=true;assert(simulate(&state,o,1)==100);
    o.memoryWarning=false;assert(simulate(&state,o,10)==100);
    assert(simulate(&state,o,10)==125);
    o.thermal=CSThermalSerious;assert(simulate(&state,o,1)==100);
    o.thermal=CSThermalNominal;o.extraGPUBytesBudget=0;assert(simulate(&state,o,100)==100);
    o.extraGPUBytesBudget=250000000;o.visibleW=1280;o.visibleH=720;assert(simulate(&state,o,120)==125); // 1.5x would be 1281 px.
    o.statsValid=false;assert(simulate(&state,o,100)==125);
    cs_scale_init(&state,CSScaleThree); o.statsValid=true;assert(simulate(&state,o,1)==250); // cap by memory even in manual mode.
    o.extraGPUBytesBudget=1000000000;assert(simulate(&state,o,1)==300);
    o.maxTextureDimension=2000;assert(simulate(&state,o,1)==200);
    o.thermal=CSThermalFair;assert(simulate(&state,o,1)==150);
    o.thermal=CSThermalCritical;assert(simulate(&state,o,1)==100);
    cs_scale_init(&state,(CSScaleChoice)72);assert(state.applied==100&&state.choice==CSScaleOne);
    o.thermal=CSThermalNominal;o.gpuBusyFraction=NAN;assert(simulate(&state,o,10)==100);
    // Explicit requested quality may use verified memory/thermal/texture
    // observations even when actual GPU/presentation metrics are unavailable.
    cs_scale_init(&state,CSScaleTwo);o.statsValid=false;o.thermal=CSThermalNominal;
    o.maxTextureDimension=4096;o.extraGPUBytesBudget=250000000;o.loading=false;
    assert(simulate(&state,o,1)==200);
    o.extraGPUBytesBudget=0;assert(simulate(&state,o,1)==100);
    cs_scale_init(&state,CSScaleAuto);o.extraGPUBytesBudget=250000000;
    assert(simulate(&state,o,15)==100); // Auto still requires genuine cadence.
    puts("PASS: render-resolution policy, headroom, actual cadence, thermal/pressure guards, independent GamePad logical size");
}

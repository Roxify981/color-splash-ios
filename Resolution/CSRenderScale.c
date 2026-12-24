#include "CSRenderScale.h"
#include <math.h>
#include <stddef.h>
#include <limits.h>
static const unsigned levels[]={100,125,150,200,250,300};
enum { count=sizeof levels/sizeof levels[0] };
static unsigned clamp_index(unsigned percent) {
    for(unsigned i=0;i<count;i++) if (levels[i]==percent) return i;
    return 0;
}
static CSScaleChoice choice_valid(CSScaleChoice c) {
    if(c==CSScaleAuto) return c;
    return (CSScaleChoice)levels[clamp_index((unsigned)c)];
}
void cs_scale_init(CSScaleState* s,CSScaleChoice c) {
    if(!s)return;
    *s=(CSScaleState){choice_valid(c),100,0,0,0};
}
bool cs_scaled_size(uint32_t w,uint32_t h,unsigned pct,CSRenderSize* out) {
    if(!out)return false;
    *out=(CSRenderSize){0,0};
    if(!w || !h || levels[clamp_index(pct)]!=pct)return false;
    uint64_t sw=((uint64_t)w*pct+50)/100,sh=((uint64_t)h*pct+50)/100;
    if(sw>UINT32_MAX || sh>UINT32_MAX || !sw || !sh)return false;
    *out=(CSRenderSize){(uint32_t)sw,(uint32_t)sh};return true;
}
static bool physically_allowed(CSScaleObservation o,unsigned p) {
    CSRenderSize r;
    if(!cs_scaled_size(o.logicalW,o.logicalH,p,&r) ||
       !o.maxTextureDimension || r.width>o.maxTextureDimension || r.height>o.maxTextureDimension)return false;
    if(p==100)return true;
    if(!o.bytesForOneXTargets || !o.extraGPUBytesBudget)return false;
    // Conservative, overflow-safe integer ceil(extra targets at p² scale).
    // If physical memory approximation is uncertain, use zero headroom.
    const uint64_t factor=(uint64_t)p*p-10000;
    if(o.bytesForOneXTargets>(UINT64_MAX-9999)/factor)return false;
    return (o.bytesForOneXTargets*factor+9999)/10000<=o.extraGPUBytesBudget;
}
static unsigned ceiling(CSScaleState* s,CSScaleObservation o) {
    if (o.thermal>=CSThermalSerious || o.memoryWarning) return 0;
    unsigned cap=0;
    const bool autoMode=s->choice==CSScaleAuto;
    const unsigned preferred=autoMode ? 250 : (unsigned)s->choice;
    for(unsigned i=1;i<count && levels[i]<=preferred;i++){
        const unsigned p=levels[i];
        if(!physically_allowed(o,p))break;
        if(autoMode) {
            // Avoid expensive supersampling: do not raise beyond panel-fit dimensions.
            // Select the best supported step that fits within both axes.
            if((uint64_t)o.logicalW*p>(uint64_t)o.visibleW*100 ||
               (uint64_t)o.logicalH*p>(uint64_t)o.visibleH*100)break;
        }
        cap=i;
    }
    if(o.thermal>=CSThermalFair && cap>2) cap=2;
    return cap;
}
unsigned cs_scale_update(CSScaleState* s,CSScaleObservation o,double dt) {
    if(!s)return 100;
    s->choice=choice_valid(s->choice);
    if(!isfinite(dt) || dt<0)dt=0;
    if(dt>2.0)dt=2.0; // don't treat a suspension as observed fast rendering.
    s->cooldown=fmax(0,s->cooldown-dt);
    unsigned i=clamp_index(s->applied);
    const unsigned cap=ceiling(s,o);
    bool valid=o.statsValid && isfinite(o.gpuBusyFraction) && isfinite(o.deadlineMissFraction) &&
        o.gpuBusyFraction>=0 && o.gpuBusyFraction<=1 &&
        o.deadlineMissFraction>=0 && o.deadlineMissFraction<=1;
    if(i>cap || o.memoryWarning || o.thermal>=CSThermalSerious) {
        i=cap; s->goodSeconds=0;s->badSeconds=0;s->cooldown=15;
    } else if(o.loading || (!valid && s->choice==CSScaleAuto)) {
        s->goodSeconds=0;s->badSeconds=0; // no inferred headroom from loading
    } else if(s->choice==CSScaleAuto) {
        // Increase only after sustained low GPU usage and negligible deadline misses.
        // Drop quickly when sustained load threatens requested presentation cadence.
        if(o.gpuBusyFraction>0.88 || o.deadlineMissFraction>0.10) {
            s->badSeconds+=dt;s->goodSeconds=0;
            if(s->badSeconds>=1.0 && i>0) { --i;s->badSeconds=0;s->cooldown=10; }
        } else if(o.gpuBusyFraction<0.55 && o.deadlineMissFraction<0.02 && o.thermal==CSThermalNominal && s->cooldown==0) {
            s->goodSeconds+=dt;s->badSeconds=0;
            if(s->goodSeconds>=5.0 && i<cap) { ++i;s->goodSeconds=0;s->cooldown=5; }
        } else { s->goodSeconds=0;s->badSeconds=0; }
    } else if(!o.loading && s->cooldown==0) {
        // Explicit choice overrides cadence quality, but not pressure/thermal limits.
        i=cap;
    }
    s->applied=levels[i];return s->applied;
}

#ifndef CS_RENDER_SCALE_H
#define CS_RENDER_SCALE_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Requested *render target* size only. Logical game coordinates do not change.
typedef enum { CSScaleAuto=0, CSScaleOne=100, CSScale125=125,
    CSScale150=150, CSScaleTwo=200, CSScale250=250, CSScaleThree=300 } CSScaleChoice;
typedef enum { CSThermalNominal, CSThermalFair, CSThermalSerious, CSThermalCritical } CSThermal;
typedef struct { uint32_t width,height; } CSRenderSize;
typedef struct {
    CSScaleChoice choice; unsigned applied;
    double goodSeconds, badSeconds, cooldown;
} CSScaleState;
typedef struct {
    uint32_t logicalW,logicalH;      // e.g. actual backend DRC logical extent.
    uint32_t visibleW,visibleH;      // game-content area in physical drawable pixels, not whole device panel.
    uint32_t maxTextureDimension;    // checked device limit.
    uint64_t bytesForOneXTargets;    // backend's conservative affected render target chain allocation estimate.
    uint64_t extraGPUBytesBudget;    // safe incremental headroom after reserves; 0 means no extra headroom.
    bool statsValid;                 // true only for measured GPU/actual-present observations.
    double gpuBusyFraction;         // GPU busy-time union / wall duration; includes generated frames.
    double deadlineMissFraction;    // actual presentations missing requested cadence budget / attempts.
    bool memoryWarning;             // immediate pressure notification.
    bool loading;                   // do not raise scale during loads or snapshot transitions.
    CSThermal thermal;
} CSScaleObservation;
void cs_scale_init(CSScaleState*,CSScaleChoice);
bool cs_scaled_size(uint32_t logicalW,uint32_t logicalH,unsigned percent,CSRenderSize*);
unsigned cs_scale_update(CSScaleState*,CSScaleObservation,double sampleSeconds);
#ifdef __cplusplus
}
#endif
#endif

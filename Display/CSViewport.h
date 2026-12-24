#ifndef CS_VIEWPORT_H
#define CS_VIEWPORT_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Integer drawable pixels, top-left origin; max X/Y exclusive.
// fit and map use the same letterboxed rectangle, also with odd margins.
typedef struct { uint32_t x, y, w, h; } CSViewport;
bool cs_fit(uint32_t drawableW, uint32_t drawableH, uint32_t gameW, uint32_t gameH, CSViewport *out);
bool cs_gamepad_point(CSViewport rect, uint32_t drawableW, uint32_t drawableH,
    double viewW, double viewH, double localX, double localY,
    uint32_t gameW, uint32_t gameH, uint32_t *x, uint32_t *y);
#ifdef __cplusplus
}
#endif
#endif

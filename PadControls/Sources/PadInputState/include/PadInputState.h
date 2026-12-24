#ifndef PAD_INPUT_STATE_H
#define PAD_INPUT_STATE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Main-thread reducer. Slots 0…255 are keyboard HID usages, 256…271 touches.
   0 means released. A slot may own several guest actions. */
typedef struct { uint32_t slots[272]; uint32_t mask; } PadSources;
void pad_sources_init(PadSources *s);
uint32_t pad_sources_set(PadSources *s, int32_t slot, uint32_t mask);
uint32_t pad_sources_clear_keys(PadSources *s);
#ifdef __cplusplus
}
#endif
#endif

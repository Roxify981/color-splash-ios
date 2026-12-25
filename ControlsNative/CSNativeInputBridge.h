#ifndef CS_NATIVE_INPUT_BRIDGE_H
#define CS_NATIVE_INPUT_BRIDGE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "CSPaintInput.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Direct logical GamePad coordinates (0..1 top-left). Invalid coordinates
   cancel, not clamp, so touches in letterboxing never hit the title. */
void cs_ps_input_touch_normalized(bool down,float x,float y);
/* Publish exactly 16 comma-separated marks in the upstream documented order.
   Source 0=touch, 1=keyboard, 2=controller. Mark strings are title-compatible
   text, not a restriction on the actual remappable key/controller identity. */
bool cs_ps_input_publish_marks(uint32_t source,const char *utf8,size_t bytes);
/* iOS VPADRead uses this solely for prompt device selection, not menu movement.
   A virtual cursor operated by a keyboard/controller remains a hardware mode. */
bool cs_ps_input_hardware_prompt(void);
/* Native menu input priority. Does not grant a settings token or change guest state. */
bool cs_ios_guest_menu_owns_touch(void);
#ifdef __cplusplus
}
#endif
#endif

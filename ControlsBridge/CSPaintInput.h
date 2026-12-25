#ifndef CS_PAINT_INPUT_H
#define CS_PAINT_INPUT_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* UI event producers may call these concurrently with the title thread.
   Inputs are off at initialization; call enable(true) after title startup.
   Call enable(false) before suspending; disable clears all pending input. */
void cs_ps_input_enable(bool enabled);
void cs_ps_input_clear(void);
/* Gate only mapped button, stick and virtual cursor input while the actual
   title captures a remap. Disable flushes queued presses and virtual taps.
   Direct physical stylus contact/pending taps remain entirely independent. */
void cs_ps_input_enable_mapped(bool enabled);
/* Send every transition (not only the final mask once per frame). */
void cs_ps_input_mask(uint32_t controls);
/* Physical controller analog values signed [-1,1], stick +Y up. */
void cs_ps_input_analog(float lx,float ly,float rx,float ry);
void cs_ps_input_cancel_virtual(void);
/* Pixel coordinates in the mapped logical GamePad extent, exclusive maxima.
   For down=false or an invalid point/surface, cancel physical contact. */
void cs_ps_input_touch_pixel(bool down,uint32_t x,uint32_t y,uint32_t w,uint32_t h);
/* Cancel stale direct stylus (screen/focus/viewport loss); no pending tap. */
void cs_ps_input_cancel_touch(void);
/* UI heartbeat, independent of guest ticks. Cursor host bits 24…28. */
void cs_ps_input_heartbeat(double dt);
/* Preferred UI driver API: monotonic display timestamp in seconds. Reject
   stale/nonfinite callbacks without moving the anchor; first sample and
   post-suspend resume never move the cursor or advance the guest clock. */
void cs_ps_input_heartbeat_at(double timestamp);
void cs_ps_input_cursor_aspect(double aspect);
void cs_ps_input_cursor_position(float *x,float *y);
#ifdef __cplusplus
}
#endif
#endif

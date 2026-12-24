#ifndef CS_IOS_ACCESSORIES_H
#define CS_IOS_ACCESSORIES_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {uint32_t bits;uint8_t data[15];} CSIOSRumble;
void cs_ios_accessories_set_active(bool active);
void cs_ios_accessories_reset(void);
bool cs_ios_take_rumble(CSIOSRumble *out);
/* Pure title-owned local manual request. No URL opening or file access here. */
size_t cs_ios_take_manual(char *out,size_t capacity);
/* Upstream game requests mic level only while MICOpen. Hardware amplitude
   is disabled unless an explicit actual-title UI setting and OS consent allow. */
bool cs_ios_mic_requested(void);
void cs_ios_mic_consent(bool allowed);
void cs_ios_set_mic_level(float rms);
bool cs_ios_mic_loud(void);
#ifdef __cplusplus
}
#endif
#endif

#ifndef CS_IOS_TITLE_VIDEO_BRIDGE_H
#define CS_IOS_TITLE_VIDEO_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>
#include "CSIOSNativeTitlePage.h"
#ifdef __cplusplus
extern "C" {
#endif
// Native title callback interface. Never construct a wrapper settings screen.
// Page IDs come only from the verified real guest page lifecycle.
enum { CS_TV_FPS_ROW=0, CS_TV_RESOLUTION_ROW=1 };
enum { CS_TV_APPLIED=0,CS_TV_UNCHANGED=1,CS_TV_INVALID=2,CS_TV_INACTIVE=3,CS_TV_SAVE_FAILED=4 };
typedef struct {unsigned fpsPreference, gamePadPercent,displayHintHz,builtinMultiplier;} CSTitleVideoStatus;
bool cs_title_video_open(uint64_t pageID);
void cs_title_video_close(uint64_t pageID);
void cs_title_video_invalidate(void);
unsigned cs_title_video_activate(uint64_t pageID,unsigned row,unsigned selectedIndex);
bool cs_title_video_query(CSTitleVideoStatus *out);
void cs_title_video_screen_changed(unsigned maxHz);
#ifdef __cplusplus
}
#endif
#ifdef __OBJC__
@class CSIOSGamePadView,NSURL;
// Actual renderer owner only. Call on main after genuine renderer boot.
bool CSIOSAttachTitleVideo(CSIOSGamePadView *view,NSURL *privatePreferencesURL,unsigned screenMaximumHz);
#endif
#endif

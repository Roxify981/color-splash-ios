#ifndef CS_IOS_NATIVE_TITLE_PAGE_H
#define CS_IOS_NATIVE_TITLE_PAGE_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Shared actual guest settings page owner/session token registry. It creates
// no UI. The verified native title action hook exclusively calls begin/end
// when its corresponding visible guest page is entered/exited.
enum {CS_NATIVE_TITLE_VIDEO=1,CS_NATIVE_TITLE_CONTROLS=2,CS_NATIVE_TITLE_MODS=3};
uint64_t cs_native_title_page_begin(unsigned kind);
bool cs_native_title_page_active(uint64_t page,unsigned kind);
void cs_native_title_page_end(uint64_t page,unsigned kind);
void cs_native_title_page_invalidate(void);
// The verified native Settings lifecycle alone publishes visibility. This
// hides only touch-control buttons in the host while the title owns the
// actual touch screen; it does not grant any page token or input authority.
void cs_native_title_dialog_set_visible(bool visible);
bool cs_native_title_dialog_visible(void);
#ifdef __cplusplus
}
#endif
#endif

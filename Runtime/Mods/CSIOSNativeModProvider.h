#ifndef CS_IOS_NATIVE_MOD_PROVIDER_H
#define CS_IOS_NATIVE_MOD_PROVIDER_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// The app owner may register real platform operations once. All callbacks only
// accept/enqueue a user-approved action; never wait for UIKit or reenter the
// guest. CString input is valid during the call only: copy before returning.
typedef struct CSIOSModPageBackendHooks {
    bool (*chooseFiles)(uint64_t operation);
    bool (*importDiscovered)(uint64_t operation,const char *sourceID);
    bool (*confirmTarget)(uint64_t operation,bool accepted);
    bool (*convertOnce)(uint64_t operation,const char *sourceID,const char *installedID);
    bool (*scanDropped)(uint64_t operation);
} CSIOSModPageBackendHooks;
enum CSIOSModPageEvent {
    CS_IOS_MOD_PAGE_SELECTED_FILES=1,CS_IOS_MOD_PAGE_REQUIRE_CONFIRMATION=2,CS_IOS_MOD_PAGE_COMPLETED=3
};
enum CSIOSModPageCompletion {
    CS_IOS_MOD_PAGE_NONE=0,CS_IOS_MOD_PAGE_SCANNED,CS_IOS_MOD_PAGE_IMPORTED,
    CS_IOS_MOD_PAGE_NEEDS_CONVERSION,CS_IOS_MOD_PAGE_CANCELLED,CS_IOS_MOD_PAGE_CONVERTED,
    CS_IOS_MOD_PAGE_APPLIED,CS_IOS_MOD_PAGE_QUEUED_RELOAD,CS_IOS_MOD_PAGE_FAILED
};
bool cs_ios_mod_page_register_backend(const CSIOSModPageBackendHooks *hooks);
// Called by actual asynchronous importer/converter/picker completion on any
// worker; queues a bounded event and rejects stale operation tokens. The
// guest/dialog owner drains it before reading or activating the native page.
bool cs_ios_mod_page_post_event(uint64_t operation,unsigned event,unsigned completion);
// Called after actual catalog initialization, before the guest starts. Registers
// the real catalog-backed native Settings Mods page once, nothing if unavailable.
bool cs_ios_register_native_mods_page(void);
void cs_ios_mod_page_drain_on_owner(void);
#ifdef __cplusplus
}
#endif
#endif

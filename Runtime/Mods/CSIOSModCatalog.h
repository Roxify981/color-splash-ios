#ifndef CS_IOS_MOD_CATALOG_H
#define CS_IOS_MOD_CATALOG_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum CSIOSScanStatus {
    CS_IOS_SCAN_READY=0,CS_IOS_SCAN_PREPARING=1,CS_IOS_SCAN_INCOMPATIBLE=2,
    CS_IOS_SCAN_AMBIGUOUS=3,CS_IOS_SCAN_FAILED=4
};
uint64_t cs_ios_mod_begin_scan(void);
bool cs_ios_mod_add_scan_item(uint64_t scan,const char *sourceID,const char *name,
                              const char *installedID,const char *contentSHA256,unsigned status);
bool cs_ios_mod_finish_scan(uint64_t scan,bool complete);
bool cs_ios_mod_opted_out(const char *sourceID);
// Exact installed-ready catalog identity, independent of active/reload state.
bool cs_ios_mod_source_ready(const char *sourceID);
#ifdef __cplusplus
}
#endif
#endif

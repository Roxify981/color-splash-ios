#ifndef CS_IOS_MOD_COMPATIBILITY_H
#define CS_IOS_MOD_COMPATIBILITY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum CSIOSModDecision {
    CS_IOS_MOD_COMPATIBLE=0,
    CS_IOS_MOD_NEEDS_CONVERSION=1,
    CS_IOS_MOD_AMBIGUOUS=2,
    CS_IOS_MOD_INCOMPATIBLE=3
};
/* Call exactly once with the verified immutable bundled title and app-private
 * ContentPacks root. The public Files directory is NOT this root. */
bool cs_ios_bind_content_compatibility(const char *immutableBaseContent,
                                       const char *privatePackRoot,
                                       const char *titleID,uint32_t version);
/* Assess one app-private staged or installed pack content directory. Never
 * reads arbitrary user paths or executes/converts input. Bounded diagnostic is
 * always NUL terminated when reasonCapacity > 0 and reason != NULL. */
unsigned cs_ios_assess_content_pack(const char *stagedContentPath,const char *titleID,
                                    uint32_t version,char *reason,size_t reasonCapacity);
#ifdef __cplusplus
}
#endif
#endif

#ifndef CS_NATIVE_SETTINGS_DIALOG_H
#define CS_NATIVE_SETTINGS_DIALOG_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum CSDialogSlot { CS_DIALOG_PRIMARY0=0,CS_DIALOG_PRIMARY1,CS_DIALOG_PRIMARY2,
    CS_DIALOG_SECONDARY0,CS_DIALOG_SECONDARY1,CS_DIALOG_OK,CS_DIALOG_SLOTS } CSDialogSlot;
typedef struct CSDialogPresentation {
    // Short, title-font-compatible labels. Empty label restores game's original
    // text only for explicitly masked original-label slots.
    char header[32],detail[32],labels[CS_DIALOG_SLOTS][24];
    uint8_t enabledMask,selectedMask,originalLabelMask;
} CSDialogPresentation;
typedef enum CSDialogResult { CS_DIALOG_HANDLED=0,CS_DIALOG_BACK_ROOT=1,CS_DIALOG_UNAVAILABLE=2 } CSDialogResult;
// Registered callbacks are immutable, process-lifetime, synchronous guest owner
// facade. Platform UI operations must enqueue to main, never wait for UIKit.
typedef struct CSDialogPageHooks {
    bool (*open)(uint64_t token);
    bool (*presentation)(uint64_t token,CSDialogPresentation *out);
    unsigned (*activate)(uint64_t token,unsigned slot);
    void (*close)(uint64_t token);
} CSDialogPageHooks;
// kinds supplied by CSIOSNativeTitlePage; only verified dialog site calls actions.
void cs_native_settings_register_page(unsigned kind,const CSDialogPageHooks *hooks);
#ifdef __cplusplus
}
#endif
#endif

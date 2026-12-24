#ifndef CS_CONTROLS_MAILBOX_H
#define CS_CONTROLS_MAILBOX_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Data only. Must be driven by an actual verified title page lifecycle.
   Thread-safe and nonblocking: title thread submits and drains responses;
   UIKit owner drains and responds. No external UI is created by this ABI. */
enum {
 CS_CM_OPEN=1,CS_CM_SNAPSHOT=2,CS_CM_SELECT_CONTROLLER=3,
 CS_CM_SET_TOUCH=4,CS_CM_CAPTURE_KEY=5,CS_CM_CAPTURE_CONTROLLER=6,
 CS_CM_CLEAR_KEY=7,CS_CM_CLEAR_CONTROLLER=8,CS_CM_CANCEL_CAPTURE=9,
 CS_CM_CLOSE=10
};
enum {CS_CM_OK=0,CS_CM_INVALID=1,CS_CM_PENDING=2,CS_CM_CANCELLED=3,CS_CM_CAPTURED=4};
enum {CS_CM_EMPTY=0,CS_CM_GOT=1,CS_CM_BUFFER_SMALL=2};
typedef struct {
 uint64_t generation,request;
 uint32_t operation,action;
 /* For capture: flags bit0 append. For setTouch: bit0 visible. */
 uint32_t flags;
 double x,y,diameter;
 /* Device session UUID, exactly ASCII UUID when selecting; otherwise zero. */
 char controller[37];
} CSControlsRequest;
typedef struct {
 uint64_t generation,request;
 uint32_t code;
 size_t bytes;
} CSControlsReply;
bool cs_controls_submit(const CSControlsRequest *request);
bool cs_controls_take(CSControlsRequest *out);
bool cs_controls_is_active(uint64_t generation);
bool cs_controls_respond(uint64_t generation,uint64_t request,uint32_t code,
                         const char *utf8,size_t bytes);
/* If BUFFER_SMALL the required byte count is returned and nothing dequeued.
   Payload may contain arbitrary UTF-8 JSON, no NUL terminator implied. */
uint32_t cs_controls_take_reply(CSControlsReply *out,char *payload,size_t capacity);
/* End the active session and discard queued edits/replies on app stop/pause. */
void cs_controls_invalidate(void);
#ifdef __cplusplus
}
#endif
#endif

#ifndef CS_TITLE_CONTROL_ROWS_H
#define CS_TITLE_CONTROL_ROWS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Native Swift owner publishes a complete title-settings row snapshot keyed
   to a genuine CS_CM_SNAPSHOT request. No UI rendered from this layer. */
uint64_t cs_title_control_rows_begin(uint64_t generation,uint64_t request,size_t deviceCount);
bool cs_title_control_rows_put(uint64_t token,uint32_t action,
    const char*name,const char*keyboard,const char*controller,const char*active,
    size_t keyboardCount,size_t controllerCount,
    bool visible,double x,double y,double diameter);
bool cs_title_control_rows_put_device(uint64_t token,size_t index,
    const char*uuid,const char*name,const char*model);
bool cs_title_control_rows_commit(uint64_t token);
void cs_title_control_rows_abort(uint64_t token);
#ifdef __cplusplus
}
#include <array>
#include <memory>
#include <string>
#include <vector>
namespace csios {
struct NativeControlRow {
    uint32_t action=0;
    std::string name,keyboard,controller,active; // primary title-safe label
    size_t keyboardCount=0,controllerCount=0;
    bool visible=false;
    double x=0,y=0,diameter=44;
};
struct NativeControlDevice {std::string uuid,name,model;};
struct NativeControlRowsSnapshot {
    uint64_t generation=0,request=0;
    std::array<NativeControlRow,29> rows;
    std::vector<NativeControlDevice> devices;
};
std::shared_ptr<const NativeControlRowsSnapshot> nativeControlRows(uint64_t generation,uint64_t request);
}
#endif
#endif

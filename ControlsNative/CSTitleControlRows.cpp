#include "CSTitleControlRows.h"
#include "CSControlsMailbox.h"
#include <bitset>
#include <cmath>
#include <cstring>
#include <mutex>
#include <limits>
namespace {
struct State {
    std::mutex lock;
    uint64_t next=0,token=0;
    bool failed=false;
    std::shared_ptr<csios::NativeControlRowsSnapshot> pending;
    std::shared_ptr<const csios::NativeControlRowsSnapshot> current;
    std::bitset<29> rows;
    std::bitset<64> devices;
} s;
bool field(const char*x){return x&&std::strlen(x)<=8192;}
bool uuid(const char*x){
    if(!x||std::strlen(x)!=36)return false;
    for(unsigned i=0;i<36;++i){const char c=x[i];if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;}
    return true;
}
}
extern "C" uint64_t cs_title_control_rows_begin(uint64_t gen,uint64_t req,size_t count){
    if(!gen||!req||count>64||!cs_controls_is_active(gen))return 0;
    std::lock_guard<std::mutex> l(s.lock);
    if(s.next==UINT64_MAX)return 0;
    s.token=++s.next;s.failed=false;s.rows.reset();s.devices.reset();
    s.pending=std::make_shared<csios::NativeControlRowsSnapshot>();s.pending->generation=gen;s.pending->request=req;s.pending->devices.resize(count);
    return s.token;
}
extern "C" bool cs_title_control_rows_put(uint64_t t,uint32_t action,const char*name,const char*keyboard,
    const char*controller,const char*active,size_t keyboardCount,size_t controllerCount,bool visible,double x,double y,double diameter){
    std::lock_guard<std::mutex> l(s.lock);
    if(!t||t!=s.token||!s.pending||s.failed)return false;
    if(action>=29||s.rows[action]||!field(name)||!field(keyboard)||!field(controller)||!field(active)||!*name||
       !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(diameter)||x<0||x>1||y<0||y>1||diameter<44||diameter>96){s.failed=true;return false;}
    s.pending->rows[action]={action,name,keyboard,controller,active,keyboardCount,controllerCount,visible,x,y,diameter};s.rows.set(action);return true;
}
extern "C" bool cs_title_control_rows_put_device(uint64_t t,size_t index,const char*id,const char*name,const char*model){
    std::lock_guard<std::mutex> l(s.lock);
    if(!t||t!=s.token||!s.pending||s.failed)return false;
    if(index>=s.pending->devices.size()||s.devices[index]||!uuid(id)||!field(name)||!field(model)){s.failed=true;return false;}
    s.pending->devices[index]={id,name,model};s.devices.set(index);return true;
}
extern "C" bool cs_title_control_rows_commit(uint64_t t){
    std::lock_guard<std::mutex> l(s.lock);
    if(!t||t!=s.token||!s.pending||s.failed||!s.rows.all()||s.devices.count()!=s.pending->devices.size()||
       !cs_controls_is_active(s.pending->generation))return false;
    s.current=s.pending;s.pending.reset();s.token=0;return true;
}
extern "C" void cs_title_control_rows_abort(uint64_t t){
    std::lock_guard<std::mutex> l(s.lock);if(t&&t==s.token){s.token=0;s.pending.reset();}
}
namespace csios {
std::shared_ptr<const NativeControlRowsSnapshot> nativeControlRows(uint64_t g,uint64_t r){
    std::lock_guard<std::mutex> l(s.lock);
    return s.current&&s.current->generation==g&&s.current->request==r?s.current:nullptr;
}
}

// Independent iOS bridge to pinned MPL-2.0 Paint Splash public interfaces.
// Compiled alongside CSPaintInput.cpp, never with original Android/desktop pad backend.
#include "CSNativeInputBridge.h"
#include "input.h"
#include "battle_marks.h"
#include <algorithm>
#include <atomic>
#include <string>
#include <cmath>

namespace { std::atomic<uint32_t> activeSource{0}; }
extern "C" void cs_ps_input_touch_normalized(bool down,float x,float y) {
    if(down && (!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>=1||y>=1)){
        cs_ps_input_cancel_touch();return;
    }
    input::set_touch(down,x,y);
}
extern "C" bool cs_ps_input_publish_marks(uint32_t source,const char *utf8,size_t bytes){
    if(source>2 || !utf8 || bytes>8192)return false;
    const std::string mark(utf8,bytes);
    if(std::count(mark.begin(),mark.end(),',')!=15 || mark.find('\0')!=std::string::npos)return false;
    // The actual upstream setter owns its synchronization.
    battle_marks::set(mark);
    activeSource.store(source,std::memory_order_release);
    return true;
}
extern "C" bool cs_ps_input_hardware_prompt(){
    return activeSource.load(std::memory_order_acquire)!=0;
}

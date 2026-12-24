// Replacement for Android/desktop jni callbacks at verified pinned MPL API.
#include "CSIOSAccessories.h"
#include "android/jni_bridge.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>

namespace {
using Clock=std::chrono::steady_clock;
struct State {
 std::mutex mu;
 bool active=false,mic=false,consent=false,rumblePending=false;
 CSIOSRumble rumble{};
 std::string manual;
 float rms=0;
 Clock::time_point levelTime{};
} state;
void silence(){state.rms=0;state.levelTime={};}
bool manualPath(const std::string &s) {
 const std::string prefix=":manual:OEBPS/";
 if(s.size()<=prefix.size()||s.size()>4096||s.compare(0,prefix.size(),prefix)!=0)return false;
 // Reject traversal, escaped paths, external schemes and controls. Resolve
 // the remaining path against the authorized local title manual root later.
 if(s.find_first_of("\\%\r\n\t")!=std::string::npos||s.find('\0')!=std::string::npos)return false;
 const size_t hash=s.find('#',prefix.size());
 const size_t end=hash==std::string::npos?s.size():hash;
 if(end==prefix.size())return false;
 size_t pos=prefix.size();
 while(pos<end){
   size_t next=s.find('/',pos);if(next==std::string::npos||next>end)next=end;
   const auto part=s.substr(pos,next-pos);
   if(part.empty()||part=="."||part==".."||part.find(':')!=std::string::npos)return false;
   pos=next+1;
 }
 return true;
}
}
namespace jni {
void rumble(const uint8_t* p,int bits){
 std::lock_guard<std::mutex> guard(state.mu);
 if(!state.active)return;
 state.rumble={};state.rumblePending=true;
 if(!p||bits<=0||bits>120)return;
 state.rumble.bits=static_cast<uint32_t>(bits);
 std::memcpy(state.rumble.data,p,static_cast<size_t>((bits+7)/8));
}
void open_manual(const std::string &link){
 if(!manualPath(link))return;
 std::lock_guard<std::mutex> guard(state.mu);if(state.active)state.manual=link;
}
void mic_listening(bool on){
 std::lock_guard<std::mutex> guard(state.mu);state.mic=on;if(!on)silence();
}
}
extern "C" void cs_ios_accessories_set_active(bool a){
 std::lock_guard<std::mutex> guard(state.mu);state.active=a;
 if(!a){state.rumblePending=false;state.rumble={};state.manual.clear();silence();}
}
extern "C" void cs_ios_accessories_reset(){
 std::lock_guard<std::mutex> guard(state.mu);
 state.active=state.mic=state.consent=state.rumblePending=false;
 state.rumble={};state.manual.clear();silence();
}
extern "C" bool cs_ios_take_rumble(CSIOSRumble*out){
 if(!out)return false;
 std::lock_guard<std::mutex> guard(state.mu);
 if(!state.active||!state.rumblePending)return false;
 *out=state.rumble;state.rumblePending=false;return true;
}
extern "C" size_t cs_ios_take_manual(char*out,size_t cap){
 std::lock_guard<std::mutex> guard(state.mu);
 if(!state.active||state.manual.empty())return 0;
 const size_t need=state.manual.size()+1;
 if(out&&cap>=need){std::memcpy(out,state.manual.c_str(),need);state.manual.clear();}
 return need;
}
extern "C" bool cs_ios_mic_requested(){
 std::lock_guard<std::mutex> guard(state.mu);return state.active&&state.mic;
}
extern "C" void cs_ios_mic_consent(bool a){
 std::lock_guard<std::mutex> guard(state.mu);state.consent=a;if(!a)silence();
}
extern "C" void cs_ios_set_mic_level(float rms){
 std::lock_guard<std::mutex> guard(state.mu);
 if(!state.active||!state.mic||!state.consent){silence();return;}
 state.rms=std::isfinite(rms)?std::clamp(rms,0.f,1.f):0.f;state.levelTime=Clock::now();
}
extern "C" bool cs_ios_mic_loud(){
 std::lock_guard<std::mutex> guard(state.mu);
 return state.active&&state.mic&&state.consent&&state.rms>=0.025f
    && Clock::now()-state.levelTime<std::chrono::milliseconds(150);
}

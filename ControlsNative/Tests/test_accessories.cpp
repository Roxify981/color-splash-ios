#include "CSIOSAccessories.h"
#include "android/jni_bridge.h"
#include "input.h"
#include <cassert>
#include <cstring>
#include <cmath>
int main(){
 CSIOSRumble r{};uint8_t p[2]={0x12,0x34};
 jni::rumble(p,16);assert(!cs_ios_take_rumble(&r)); // inactive
 cs_ios_accessories_set_active(true);
 input::rumble(p,16);p[0]=99;assert(cs_ios_take_rumble(&r)&&r.bits==16&&r.data[0]==0x12&&r.data[1]==0x34);
 jni::rumble(nullptr,0);assert(cs_ios_take_rumble(&r)&&r.bits==0);
 jni::rumble(p,121);assert(cs_ios_take_rumble(&r)&&r.bits==0);
 jni::open_manual("https://invalid");jni::open_manual(":manual:OEBPS/../wrong");
 assert(cs_ios_take_manual(nullptr,0)==0);
 jni::open_manual(":manual:OEBPS/index.html#Controls");size_t n=cs_ios_take_manual(nullptr,0);
 char out[128]{};assert(n>0&&cs_ios_take_manual(out,n-1)==n&&cs_ios_take_manual(out,sizeof out)==n);
 assert(std::strcmp(out,":manual:OEBPS/index.html#Controls")==0&&cs_ios_take_manual(out,sizeof out)==0);
 jni::mic_listening(true);assert(cs_ios_mic_requested());cs_ios_set_mic_level(.9f);assert(!cs_ios_mic_loud());
 cs_ios_mic_consent(true);assert(!cs_ios_mic_loud());cs_ios_set_mic_level(.9f);assert(cs_ios_mic_loud());
 cs_ios_set_mic_level(NAN);assert(!cs_ios_mic_loud());cs_ios_set_mic_level(.9f);assert(cs_ios_mic_loud());
 cs_ios_accessories_set_active(false);assert(!cs_ios_mic_requested()&&!cs_ios_mic_loud());
 cs_ios_accessories_set_active(true);assert(cs_ios_mic_requested()&&!cs_ios_mic_loud());
 jni::mic_listening(false);assert(!cs_ios_mic_requested());cs_ios_accessories_reset();
}

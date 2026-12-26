#!/usr/bin/env python3
from pathlib import Path
import subprocess,sys,tempfile
s=Path(sys.argv[1]).read_text()
src=s[s.index("void on_swap()"):s.index("void after_read(")]
prefix=r'''
#include <cassert>
#include <atomic>
#include <cstdint>
#include <chrono>
#include <cstring>
#include <iostream>
#define PAINTSPLASH_TARGET_IOS 1
#define LOG(...) do{}while(0)
namespace game_state{constexpr uint32_t kTitle=1,kPlaying=2,kBattle=4,kChoosing=8,kReady=16;uint32_t flags=kTitle;uint32_t now(){return flags;}}
namespace ss{unsigned load_count(){return 0;}}
constexpr unsigned kSystem=1,kScenes=2,kByte=4,kOurs=3,kTvOnGamePad=0x60;
constexpr std::chrono::seconds kSettle{2};
std::atomic<bool> g_want{true};
std::atomic<std::chrono::steady_clock::time_point> g_changed{};
constexpr uint32_t systemPtr=100,settingsPtr=200,livePtr=300,scenesPtr=400,simple=500,drc=600;
uint32_t scene=simple;uint8_t mode=0;unsigned sceneWrites=0;bool drcAvailable=true;
bool ok(uint32_t p){return p==systemPtr||p==settingsPtr||p==livePtr||p==scenesPtr;}
uint32_t ld32(uint32_t p){if(p==kSystem)return systemPtr;if(p==kScenes)return scenesPtr;if(p==systemPtr+0x10)return settingsPtr;if(p==settingsPtr)return livePtr;if(p==scenesPtr+0x108)return scene;assert(false);return 0;}
uint8_t ld8(uint32_t p){assert(p==livePtr+kByte);return mode;}
void st8(uint32_t p,uint8_t v){if(p==livePtr+kByte)mode=v;else assert(p==settingsPtr+4+kByte||p==simple+kTvOnGamePad);}
void st32(uint32_t p,uint32_t v){assert(p==scenesPtr+0x108);scene=v;++sceneWrites;}
uint32_t drawing(uint32_t p,const char* name){assert(p==scenesPtr);return std::strcmp(name,"simple")==0?simple:drcAvailable?drc:0;}
void give_buttons(uint32_t,uint32_t,bool){}
bool can_switch(uint32_t s,bool on){return (s&game_state::kTitle)||(on&&(s&game_state::kChoosing))||(s&game_state::kReady);}
uint8_t players_choice(){return 0;}
'''
test=r'''
int main(){
 // Valid title scene, DRC exists; no two-second delay.
 on_swap();assert(scene==drc&&mode==kOurs&&sceneWrites==1);
 on_swap();assert(sceneWrites==1);
 // A repeated stock TV choice while on title is corrected immediately.
 scene=simple;mode=0;on_swap();assert(scene==drc&&mode==kOurs&&sceneWrites==2);
 // No arbitrary scene or missing target can become a write.
 scene=700;mode=0;on_swap();assert(scene==700&&sceneWrites==2);
 scene=simple;drcAvailable=false;on_swap();assert(scene==simple&&sceneWrites==2);
 // No immediate in-game switch.
 drcAvailable=true;game_state::flags=game_state::kPlaying;on_swap();assert(sceneWrites==2);
 // Existing non-iOS / want=false policy retained (no forced DRC).
 game_state::flags=game_state::kTitle;g_want=false;on_swap();assert(sceneWrites==2);
 std::cout<<"PASS title DRC recovery: no settle delay for matching title scene; no repeated writes, unknown/missing/in-game scenes untouched\n";
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'x.cpp';p.write_text(prefix+src+test);exe=Path(d)/'x'
 subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

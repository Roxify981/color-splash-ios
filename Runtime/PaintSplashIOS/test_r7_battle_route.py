from pathlib import Path
import subprocess
s=Path('menu_pad.cpp').read_text()
b=s[s.index('void battle(input::PadState&'):s.index('void lists(Cpu*')]
r=s[s.index('void read(Cpu* c, input::PadState& pad)'):s.index('static void hold_pulse')]
prefix=r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>
struct Cpu{};
namespace input { enum : uint32_t {kA=1,kB=2,kX=4,kUp=8,kDown=16,kLeft=32,kRight=64,kL=128,kR=256,kZL=512,kZR=1024,kEasy=2048};struct PadState{uint32_t buttons=0;float lx=0,ly=0,rx=0,ry=0;bool touch=false;float tx=0,ty=0;};}
namespace game_state{enum:uint32_t{kTitle=1,kPlaying=2,kMenu=4,kBattle=16,kChoosing=32,kCutout=64,kOffTv=128,kReady=512,kWorldMap=4096,kLooking=8192};uint32_t state=kBattle|kChoosing|kOffTv;uint32_t now(){return state;}}
namespace real60{int pictures(int x){return x;}}
namespace game_menu{void toggle(){}}
constexpr uint32_t kDirs=input::kUp|input::kDown|input::kLeft|input::kRight,kShoulders=input::kL|input::kR|input::kZL|input::kZR,kMenu=100,kBattleUi=200,kBattleStep=2,kBattleCards=4,kBattleInfo=6,kBattleAsks=8,kBattleSpins=16,kChooses=1,kPlays=2;
constexpr int kMissingFrames=20;constexpr float kWidth=1280,kHeight=720,kDonePainting=500;
enum Dir{kNone,kUp,kDown,kLeft,kRight};
struct Box{float x0=0,y0=0,x1=0,y1=0;float y()const{return (y0+y1)/2;}};
struct Target{uint32_t layout=0,id=0;Box box{};bool enabled=true;};
struct Frame{uint32_t panel=0;int card=-1;};Frame g_frame;
struct Finger{};Finger g_finger;
struct Repeat{Dir last=kNone;Dir step(Dir d){last=d;return d;}}g_repeat;
Target g_at;unsigned g_buttons=0,g_page=0,g_kept_dirs=0;int g_tabs_due=0,g_missing=0;
bool g_touch_used=false,g_kept_a=false,g_kept_way=false,g_shared_a=false,g_on_card=true,g_by_finger=false;
uint32_t step_value=kChooses;
bool ok(uint32_t p){return p==1000;}
uint32_t ld32(uint32_t p){if(p==kBattleUi)return 1000;if(p==1000+kBattleStep)return step_value;return 0;}
uint8_t ld8(uint32_t){return 0;}
Dir direction(uint32_t m,float,float,Dir){return m&input::kUp?kUp:m&input::kDown?kDown:m&input::kLeft?kLeft:m&input::kRight?kRight:kNone;}
std::vector<Target> battle_buttons(uint32_t ui){return {{ui,1,{20,600,50,650}}};}
bool card_box(uint32_t,Box& b){b={100,300,150,400};return true;}
const Target* find(const std::vector<Target>& a,uint32_t ui,uint32_t id){for(auto& t:a)if(t.layout==ui&&t.id==id)return &t;return nullptr;}
const Target* step(const std::vector<Target>& a,const Box&,Dir d){return d==kDown&&!a.empty()?&a[0]:nullptr;}
struct Show{bool on=false;Box box{};};void show(Show){}
void touch(const Box&,const Box&,bool=false){}
void walk_world_map(input::PadState&){}
void hold_to_spin(input::PadState&,uint32_t,uint32_t){}
bool move_finger(input::PadState&){return false;}
void game_menu_unused(Cpu*,uint32_t,input::PadState&,uint32_t,bool){}
#define game_menu(...) game_menu_unused(__VA_ARGS__)
void cutout(Cpu*,input::PadState&,uint32_t){}
void lists(Cpu*,input::PadState&,uint32_t){}
'''
test=r'''
int main(){
 Cpu c; input::PadState p;
 // Stale auxiliary navigation ownership exists; real pointer selects card.
 g_on_card=false;g_at={1000,1,{20,600,50,650}};g_kept_way=true;
 p.touch=true;p.tx=.3f;p.ty=.7f;read(&c,p);assert(p.touch&&p.tx==.3f&&p.ty==.7f);
 p={};p.buttons=input::kUp;read(&c,p);assert(p.buttons==input::kUp&&!p.touch);
 // New battle choosing phase resets stale auxiliary ownership; auxiliary Down still consumes.
 p={};read(&c,p);game_state::state=game_state::kOffTv|game_state::kReady;p={};read(&c,p);
 g_on_card=false;g_kept_way=true;g_at={1000,1,{20,600,50,650}};
 game_state::state=game_state::kBattle|game_state::kChoosing|game_state::kOffTv;p={};p.buttons=input::kUp;read(&c,p);assert(p.buttons==input::kUp);
 p={};read(&c,p);p.buttons=input::kDown;read(&c,p);assert(!(p.buttons&input::kDown)&&!g_on_card);
 std::cout<<"PASS: pointer coordinates unchanged, native selected-card Up survives stale ownership, entering choosing resets, auxiliary Down still consumed\n";
}
'''
prefix += r"""
#define PAINTSPLASH_TARGET_IOS 1
unsigned traced=0;
void cs_ios_settings_trace(const char*,unsigned step,unsigned flags,unsigned reason) noexcept {
 if(reason==0){assert(step==kChooses);assert((flags&7u)==7u);++traced;}
}
"""
test=test.replace('std::cout<<','assert(traced==2); std::cout<<')
Path("candidate.cpp").write_text(prefix+b+r+test)
subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror","candidate.cpp","-o","candidate"],check=True)
subprocess.run(["./candidate"],check=True)

#include "CSPaintInput.h"
#include "input.h"
#include <cassert>
#include <cmath>
#include <thread>
using namespace input;
constexpr uint32_t b(unsigned x){return 1u<<x;}
int main(){
  cs_ps_input_mask(b(0)); assert(!read().buttons);
  cs_ps_input_enable(true);
  // Every independently numbered host button maps exactly to upstream name.
  constexpr uint32_t want[] = {kA,kB,kX,kY,kL,kR,kZL,kZR,kPlus,kMinus,kUp,kDown,kLeft,kRight};
  for(unsigned i=0;i<14;++i){cs_ps_input_clear();cs_ps_input_mask(b(i));assert(read().buttons==want[i]);}
  cs_ps_input_clear();cs_ps_input_mask(b(22)|b(23)|b(31));assert(read().buttons==(kStickL|kStickR));
  cs_ps_input_clear();cs_ps_input_mask(b(0));cs_ps_input_mask(0);
  assert(!held(kA) && read().buttons==kA && read().buttons==0);
  cs_ps_input_mask(b(0)|b(1));assert(held(kA|kX));assert(read().buttons==(kA|kB));
  assert(read().buttons==(kA|kB));
  cs_ps_input_clear();cs_ps_input_mask(b(14)|b(17)|b(19)|b(20));
  auto p=read();assert(p.lx>0 && p.ly>0 && p.rx<0 && p.ry<0);
  assert(std::abs(std::hypot(p.lx,p.ly)-1)<1e-6);
  cs_ps_input_clear();cs_ps_input_analog(.32f,-.4f,.1f,.8f);
  p=read();assert(p.lx==.32f && p.ly==-.4f && p.rx==.1f && p.ry==.8f);
  cs_ps_input_mask(b(14));p=read();assert(p.ly==1 && p.lx==0 && p.ry==.8f);
  cs_ps_input_clear();cs_ps_input_analog(5,2,NAN,.2f);p=read(); assert(std::abs(std::hypot(p.lx,p.ly)-1)<1e-6 && p.rx==0);
  cs_ps_input_clear();cs_ps_input_mask(b(14)|b(15));assert(read().ly==0);
  cs_ps_input_clear();cs_ps_input_mask(b(14));cs_ps_input_mask(0);assert(read().ly==1 && read().ly==0);
  cs_ps_input_touch_pixel(true,0,0,854,480);
  cs_ps_input_touch_pixel(false,0,0,0,0);
  p=read();assert(p.touch && p.tx>0 && p.tx<.01 && p.ty>0 && p.ty<.01);
  assert(!read().touch);
  cs_ps_input_touch_pixel(true,853,479,854,480);p=read();
  assert(p.touch && p.tx<1 && p.tx>.99 && p.ty<1 && p.ty>.99);
  cs_ps_input_touch_pixel(true,854,479,854,480);assert(!read().touch);
  cs_ps_input_touch_pixel(true,0,0,0,0);assert(!read().touch);
  set_touch(true,.5f,.25f);assert(read().tx==.5f && read().ty==.25f);
  set_touch(true,NAN,.5f);assert(!read().touch);
  cs_ps_input_mask(b(0));cs_ps_input_touch_pixel(true,1,1,3,3);
  cs_ps_input_enable(false);assert(!read().touch && !read().buttons);
  cs_ps_input_mask(b(0));cs_ps_input_enable(true);assert(!read().buttons);
  // Native title remap starts between UI press/release and guest polling.
  // Disable mapped input atomically: old pending A/virtual touch must not
  // navigate the native page, and input while captured must not leak out.
  cs_ps_input_clear();
  cs_ps_input_mask(b(0)|b(28));cs_ps_input_mask(0);
  cs_ps_input_analog(.5f,.5f,-.5f,-.5f);
  cs_ps_input_enable_mapped(false);
  p=read();assert(!p.buttons&&!p.touch&&p.lx==0&&p.ly==0&&p.rx==0&&p.ry==0);
  cs_ps_input_mask(b(0)|b(26)|b(28));cs_ps_input_analog(1,1,1,1);
  cs_ps_input_heartbeat(.08);
  p=read();assert(!held(kA)&&!p.buttons&&!p.touch&&p.lx==0&&p.ly==0&&p.rx==0&&p.ry==0);
  // Genuine finger input and quick taps are independent during capture.
  set_touch(true,.2f,.7f);p=read();assert(p.touch&&p.tx==.2f&&p.ty==.7f&&!p.buttons);
  cs_ps_input_enable_mapped(false); // repeat must preserve real finger
  p=read();assert(p.touch&&p.tx==.2f&&p.ty==.7f);
  set_touch(false,0,0);assert(!read().touch);
  set_touch(true,.3f,.6f);set_touch(false,0,0);
  cs_ps_input_enable_mapped(true);
  p=read();assert(p.touch&&p.tx==.3f&&p.ty==.6f&&!p.buttons);assert(!read().touch);
  // Resume does not replay captured hardware, but new valid input works.
  assert(!read().buttons&&!held(kA));
  cs_ps_input_mask(b(1));set_touch(true,.4f,.2f);
  p=read();assert(p.buttons==kB&&p.touch&&p.tx==.4f&&p.ty==.2f);
  cs_ps_input_enable_mapped(false);
  p=read();assert(!p.buttons&&p.touch&&p.tx==.4f&&p.ty==.2f);
  cs_ps_input_enable_mapped(true);cs_ps_input_mask(b(3));
  p=read();assert(p.buttons==kY&&p.touch);
  cs_ps_input_clear();
  // Actual production heartbeat consumes absolute display timestamps. A
  // stale/NaN callback cannot rewind the anchor or double-credit motion.
  cs_ps_input_cursor_aspect(16.0/9.0);
  auto cursorX=[](){float x=0;cs_ps_input_cursor_position(&x,nullptr);return x;};
  const float x0=cursorX();cs_ps_input_mask(b(27));
  cs_ps_input_heartbeat_at(10.0);assert(cursorX()==x0);
  cs_ps_input_heartbeat_at(10.05);
  const float x1=cursorX();
  assert(std::abs(x1-x0-.75*.05/(16.0/9.0))<1e-6);
  cs_ps_input_heartbeat_at(10.02);assert(cursorX()==x1);
  cs_ps_input_heartbeat_at(NAN);assert(cursorX()==x1);
  cs_ps_input_heartbeat_at(10.06);
  assert(std::abs(cursorX()-x0-.75*.06/(16.0/9.0))<1e-6);
  // Valid samples match the existing capped elapsed-time API.
  const float beforeValid=cursorX();cs_ps_input_heartbeat_at(10.08);
  const float deltaValid=cursorX()-beforeValid;
  const float beforeDelta=cursorX();cs_ps_input_heartbeat(.02);
  assert(std::abs(cursorX()-beforeDelta-deltaValid)<1e-6);
  const float beforeGap=cursorX();cs_ps_input_heartbeat_at(11.08);
  assert(std::abs(cursorX()-beforeGap-.75*.1/(16.0/9.0))<1e-6);
  assert(!read().touch); // motion alone is not stylus input
  cs_ps_input_enable_mapped(false);cs_ps_input_enable_mapped(true);
  cs_ps_input_mask(b(27));const float beforeResume=cursorX();
  cs_ps_input_heartbeat_at(999.0);assert(cursorX()==beforeResume);
  cs_ps_input_heartbeat_at(999.01);
  assert(std::abs(cursorX()-beforeResume-.75*.01/(16.0/9.0))<1e-6);
  cs_ps_input_clear();
  std::thread producer([](){for(unsigned i=0;i<10000;++i)cs_ps_input_mask(i&1?b(0):0);});
  for(int i=0;i<10000;++i)assert((read().buttons&~kA)==0);
  producer.join();cs_ps_input_clear();assert(!read().buttons);
}

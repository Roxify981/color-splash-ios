// Independent host adapter against Paint Splash's public controller API.
// Include upstream runtime/src from revision c0ccf4b74c224f4e2957e64863a008fbdd6612cc.
// No guest code or proprietary assets.
#include "CSPaintInput.h"
#include "input.h"
#if defined(PAINTSPLASH_IOS_NATIVE_INPUT)
#include "android/jni_bridge.h"
#endif
#include "CSPointerArbiter.h"
#include <cmath>
#include <mutex>

namespace {
// Host enums mirror PadAction in ControlProfile.swift, not any guest ABI.
enum Action: uint32_t {
  A,B,X,Y,L,R,ZL,ZR,Plus,Minus,Up,Down,Left,Right,
  LSUp,LSDown,LSLeft,LSRight,RSUp,RSDown,RSLeft,RSRight,LSClick,RSClick,CursorUp,CursorDown,CursorLeft,CursorRight,CursorTap
};
using namespace input;
constexpr struct { Action host; uint32_t guest; } pairs[] = {
 {A,kA},{B,kB},{X,kX},{Y,kY},{L,kL},{R,kR},{ZL,kZL},{ZR,kZR},
 {Plus,kPlus},{Minus,kMinus},{Up,kUp},{Down,kDown},{Left,kLeft},{Right,kRight},
 {LSClick,kStickL},{RSClick,kStickR}
};
constexpr uint32_t mask(Action a) noexcept { return 1u << a; }
constexpr uint32_t validBits = (1u << (CursorTap+1)) - 1;
struct Bridge {
  std::mutex lock;
  bool enabled = false, mappedEnabled = true;
  uint32_t current = 0, pendingDown = 0;
  CSPointerArbiter pointer{};
  float lx=0,ly=0,rx=0,ry=0;
  double lastHeartbeat=0;
  bool heartbeatKnown=false;
  Bridge(){cs_pa_init(&pointer,16.0/9.0);}
  void cursorHeartbeat(double dt) noexcept {
    const uint32_t bits=current;
    cs_pa_virtual(&pointer,
        float(bool(bits&mask(CursorRight)))-float(bool(bits&mask(CursorLeft))),
        float(bool(bits&mask(CursorUp)))-float(bool(bits&mask(CursorDown))),
        (bits&mask(CursorTap))!=0,dt);
  }
  void clearMapped() noexcept {
    current = pendingDown = 0;lx=ly=rx=ry=0;
    heartbeatKnown=false;lastHeartbeat=0;
    cs_pa_cancel_virtual(&pointer);
  }
  void clear() noexcept {
    clearMapped();cs_pa_clear(&pointer);
  }
};
Bridge bridge;
uint32_t buttons(uint32_t bits) noexcept {
  uint32_t result = 0;
  for(auto p:pairs) if(bits & mask(p.host)) result |= p.guest;
  return result;
}
float axis(uint32_t current,uint32_t pending,Action neg,Action pos) noexcept {
  const uint32_t both = mask(neg)|mask(pos);
  // Prefer current direction; use brief digital tap only if no held direction.
  uint32_t bits = (current & both) ? current : pending;
  return float(bool(bits & mask(pos))) - float(bool(bits & mask(neg)));
}
void stick(float &x,float &y,uint32_t current,uint32_t pending,
           Action left,Action right,Action down,Action up) noexcept {
  x = axis(current,pending,left,right);
  y = axis(current,pending,down,up);
  if(x != 0 && y != 0) { constexpr float unitDiag = 0.7071067811865475f; x *= unitDiag; y *= unitDiag; }
}
}
extern "C" void cs_ps_input_enable(bool enabled) {
  std::lock_guard<std::mutex> l(bridge.lock);
  // Actual transition only; repeated enable does not erase active controls.
  if(bridge.enabled != enabled) bridge.clear();
  bridge.enabled = enabled;
}
extern "C" void cs_ps_input_clear() {
  std::lock_guard<std::mutex> l(bridge.lock);
  bridge.clear();
}
extern "C" void cs_ps_input_enable_mapped(bool enabled) {
  std::lock_guard<std::mutex> l(bridge.lock);
  if(bridge.mappedEnabled != enabled) bridge.clearMapped();
  bridge.mappedEnabled=enabled;
}
extern "C" void cs_ps_input_mask(uint32_t bits) {
  std::lock_guard<std::mutex> l(bridge.lock);
  if(!bridge.enabled || !bridge.mappedEnabled) return;
  bits &= validBits;
  bridge.pendingDown |= bits & ~bridge.current;
  bridge.current = bits;
  cs_pa_virtual(&bridge.pointer,
      float(bool(bits&mask(CursorRight)))-float(bool(bits&mask(CursorLeft))),
      float(bool(bits&mask(CursorUp)))-float(bool(bits&mask(CursorDown))),
      (bits&mask(CursorTap))!=0,0);
}
extern "C" void cs_ps_input_analog(float lx,float ly,float rx,float ry) {
  std::lock_guard<std::mutex> l(bridge.lock);
  if(!bridge.enabled || !bridge.mappedEnabled)return;
  const auto clip=[](float x){return std::isfinite(x)?std::fmax(-1.f,std::fmin(1.f,x)):0.f;};
  bridge.lx=clip(lx);bridge.ly=clip(ly);bridge.rx=clip(rx);bridge.ry=clip(ry);
  float left=std::hypot(bridge.lx,bridge.ly),right=std::hypot(bridge.rx,bridge.ry);
  if(left>1){bridge.lx/=left;bridge.ly/=left;}
  if(right>1){bridge.rx/=right;bridge.ry/=right;}
}
extern "C" void cs_ps_input_cancel_virtual() {
  std::lock_guard<std::mutex> l(bridge.lock);cs_pa_cancel_virtual(&bridge.pointer);
}
extern "C" void cs_ps_input_touch_pixel(bool down,uint32_t x,uint32_t y,uint32_t w,uint32_t h) {
  std::lock_guard<std::mutex> l(bridge.lock);
  if(!bridge.enabled) return;
  if(!down) {cs_pa_direct(&bridge.pointer,false,0,0);return;}
  if(x>=w || y>=h){cs_pa_cancel_direct(&bridge.pointer);return;}
  cs_pa_set_aspect(&bridge.pointer,double(w)/double(h));
  cs_pa_direct(&bridge.pointer,true,float((double(x)+0.5)/double(w)),float((double(y)+0.5)/double(h)));
}
extern "C" void cs_ps_input_cancel_touch(){
  std::lock_guard<std::mutex> l(bridge.lock);cs_pa_cancel_direct(&bridge.pointer);
}
extern "C" void cs_ps_input_heartbeat(double dt){
  std::lock_guard<std::mutex> l(bridge.lock);
  if(!bridge.enabled || !bridge.mappedEnabled)return;
  bridge.cursorHeartbeat(dt);
}
extern "C" void cs_ps_input_heartbeat_at(double timestamp){
  std::lock_guard<std::mutex> l(bridge.lock);
  if(!bridge.enabled || !bridge.mappedEnabled)return;
  double dt=0;
  if(std::isfinite(timestamp)){
    if(!bridge.heartbeatKnown){
      bridge.heartbeatKnown=true;bridge.lastHeartbeat=timestamp;
    }else if(timestamp>=bridge.lastHeartbeat){
      dt=std::fmin(.1,timestamp-bridge.lastHeartbeat);
      bridge.lastHeartbeat=timestamp;
    }
    // A stale finite callback is not a new time origin. Otherwise the next
    // valid callback credits a portion of elapsed wall time twice.
  }
  bridge.cursorHeartbeat(dt);
}
extern "C" void cs_ps_input_cursor_aspect(double aspect){
  std::lock_guard<std::mutex> l(bridge.lock);cs_pa_set_aspect(&bridge.pointer,aspect);
}
extern "C" void cs_ps_input_cursor_position(float*x,float*y){
  std::lock_guard<std::mutex> l(bridge.lock);
  if(x)*x=bridge.pointer.cursorX;
  if(y)*y=bridge.pointer.cursorY;
}
namespace input {
PadState read() {
  std::lock_guard<std::mutex> l(bridge.lock);
  PadState out{};
  if(!bridge.enabled) return out;
  out.buttons = buttons(bridge.current | bridge.pendingDown);
  stick(out.lx,out.ly,bridge.current,bridge.pendingDown,LSLeft,LSRight,LSDown,LSUp);
  stick(out.rx,out.ry,bridge.current,bridge.pendingDown,RSLeft,RSRight,RSDown,RSUp);
  // Choose the stronger source for each stick; digital wins equal-magnitude ties.
  if(std::hypot(bridge.lx,bridge.ly)>std::hypot(out.lx,out.ly)){out.lx=bridge.lx;out.ly=bridge.ly;}
  if(std::hypot(bridge.rx,bridge.ry)>std::hypot(out.rx,out.ry)){out.rx=bridge.rx;out.ry=bridge.ry;}
  CSPointerSample touch{};
  cs_pa_read(&bridge.pointer,&touch);
  out.touch=touch.down;out.tx=touch.x;out.ty=touch.y;
  bridge.pendingDown = 0;
  return out;
}
bool held(uint32_t bits) {
  std::lock_guard<std::mutex> l(bridge.lock);
  return bridge.enabled && (buttons(bridge.current) & bits) != 0;
}
// Upstream's alternate host API allows normalized GamePad touch coordinates.
// Preserve the same latching behavior. The iOS surface uses touch_pixel.
void set_touch(bool down,float x,float y) {
  std::lock_guard<std::mutex> l(bridge.lock);
  if(!bridge.enabled) return;
  cs_pa_direct(&bridge.pointer,down,x,y);
}
// Device haptics not currently implemented; this is not a gameplay input.
void rumble(const uint8_t* data,int bits) {
#if defined(PAINTSPLASH_IOS_NATIVE_INPUT)
  jni::rumble(data,bits);
#else
  (void)data;(void)bits;
#endif
}
}

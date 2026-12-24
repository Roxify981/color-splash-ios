#include "../CSPaintSplashDisplay.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
static bool requested=false,confirmed=false;
static uint32_t gameFlags=0,physicalW=0,physicalH=0;
static int multiplier=-1,qualityCalls=0;
static double aspect=854.0/480.0;
static float scale=0;
namespace one_picture { void want(bool flag){assert(flag); requested=flag;} }
namespace game_state { uint32_t now(){return gameFlags;} }
namespace gfx {
void set_backdrop_tv(bool enabled){assert(!enabled);}
void set_drc_shape(int shape){assert(shape==0);}
void set_drc_spread(float a,bool whole){assert(a==0&&!whole);}
void set_drc_physical(uint32_t w,uint32_t h){physicalW=w;physicalH=h;}
void set_tv_physical(uint32_t w,uint32_t h){assert(w==physicalW&&h==physicalH);}
void set_layout(ScreenRect tv,ScreenRect drc,bool visible,bool off){assert(tv.w<0);assert(visible&&drc.w==physicalW&&drc.h==physicalH);confirmed=off;}
float drc_picture_aspect(){return static_cast<float>(aspect);}
void set_drc_resolution_scale(float v){++qualityCalls;scale=v;}
void set_resolution_scale(float v){assert(v==scale);}
void request_builtin_frame_generation(int v){multiplier=v;}
}
int main(){
  cs_ios::PaintSplashDisplay d(854,480);
  d.configureBeforeBoot(); assert(requested);
  d.setDrawableExtent(2400,1200); assert(!confirmed);
  float x,y;
  assert(!d.mapTouch(1200,600,600,300,x,y));
  gameFlags=game_state::kOffTv; assert(d.refreshLayout()&&confirmed);
  assert(d.mapTouch(1200,600,600,300,x,y)&&std::abs(x-.5f)<.0001f&&std::abs(y-.5f)<.0001f);
  assert(!d.mapTouch(1200,600,0,300,x,y));
  d.applyInternalScale(200);assert(qualityCalls==1&&scale==2);
  d.applyInternalScale(200);assert(qualityCalls==1);
  assert(d.mapTouch(1200,600,600,300,x,y)&&std::abs(x-.5f)<.0001f);
  d.choosePresentationFPS(120,120);assert(multiplier==4);
  d.choosePresentationFPS(120,60);assert(multiplier==2);
  d.choosePresentationFPS(30,120);assert(multiplier==0);
  gameFlags=0;assert(!d.refreshLayout()&&!confirmed&&!d.mapTouch(1200,600,600,300,x,y));
  std::puts("PASS: synthetic UIKit-to-PaintSplash display API binding, actual off-TV guard, scale/FPS separation");
}

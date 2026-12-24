#pragma once
#include <cstdint>
namespace gfx {
struct ScreenRect { float x,y,w,h; };
void set_backdrop_tv(bool);
void set_drc_shape(int);
void set_drc_spread(float,bool);
void set_drc_physical(uint32_t,uint32_t);
void set_tv_physical(uint32_t,uint32_t);
void set_layout(ScreenRect,ScreenRect,bool,bool);
float drc_picture_aspect();
void set_drc_resolution_scale(float);
void set_resolution_scale(float);
void request_builtin_frame_generation(int);
}

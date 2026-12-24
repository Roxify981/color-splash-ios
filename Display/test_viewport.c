#include "CSViewport.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static void check_equal(uint32_t a,uint32_t b){assert(a==b);}
int main(void){
    CSViewport r;
    assert(!cs_fit(0,1,1,1,&r)); assert(!cs_fit(10,1,1,1000,&r));
    assert(!cs_fit(8,8,8,8,NULL));
    assert(cs_fit(1001,500,800,450,&r));
    check_equal(r.x,56); check_equal(r.y,0); check_equal(r.w,888); check_equal(r.h,500);
    uint32_t x=5,y=7;
    assert(!cs_gamepad_point(r,1001,500,1001,500,55,250,800,450,&x,&y));
    check_equal(x,5); check_equal(y,7);
    assert(cs_gamepad_point(r,1001,500,1001,500,56,0,800,450,&x,&y));
    check_equal(x,0); check_equal(y,0);
    assert(!cs_gamepad_point(r,1001,500,1001,500,944,250,800,450,&x,&y));
    assert(cs_gamepad_point(r,1001,500,1001,500,943.999,499.999,800,450,&x,&y));
    check_equal(x,799); check_equal(y,449);
    assert(cs_fit(1200,1800,800,450,&r)); check_equal(r.y,562); check_equal(r.h,675);
    assert(!cs_gamepad_point(r,1200,1800,400,600,200,0,800,450,&x,&y));
    assert(cs_gamepad_point(r,1200,1800,400,600,200,300,800,450,&x,&y));
    check_equal(x,400); check_equal(y,225);
    assert(!cs_gamepad_point(r,1200,1800,400,600,NAN,1,800,450,&x,&y));
    assert(!cs_gamepad_point(r,1200,1800,400,INFINITY,1,1,800,450,&x,&y));
    assert(!cs_gamepad_point((CSViewport){UINT32_MAX,1,1,1},10,10,10,10,1,1,5,5,&x,&y));
    assert(cs_fit(UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX,&r));
    check_equal(r.x,0); check_equal(r.w,UINT32_MAX);
    assert(cs_gamepad_point(r,UINT32_MAX,UINT32_MAX,1,1,0.5,0.5,UINT32_MAX,UINT32_MAX,&x,&y));
    check_equal(x,UINT32_MAX/2); check_equal(y,UINT32_MAX/2);
    assert(cs_fit(2560,1440,854,480,&r));
    for (uint32_t i=0;i<854;i++) for(uint32_t j=0;j<480;j++){
        // Rendered logical pixel center → view point → original GamePad pixel.
        double a=(r.x+((i+0.5)*r.w/854.0))*932.0/2560.0;
        double b=(r.y+((j+0.5)*r.h/480.0))*485.0/1440.0;
        assert(cs_gamepad_point(r,2560,1440,932,485,a,b,854,480,&x,&y));
        check_equal(x,i); check_equal(y,j);
    }
    puts("viewport and 409,920 coordinate round-trips passed"); return 0;
}

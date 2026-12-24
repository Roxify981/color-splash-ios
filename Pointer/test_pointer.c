#include "CSPointerArbiter.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static CSPointerSample sample(CSPointerArbiter*a){CSPointerSample s;cs_pa_read(a,&s);return s;}
int main(void) {
 CSPointerArbiter a;cs_pa_init(&a,16.0/9.0);assert(!sample(&a).down);
 cs_pa_virtual(&a,1,0,false,.1);assert(!sample(&a).down&&a.cursorX>.5);
 cs_pa_virtual(&a,0,0,true,0);assert(sample(&a).owner==CS_POINTER_VIRTUAL);
 cs_pa_virtual(&a,0,1,true,.1);CSPointerSample p=sample(&a);assert(p.owner==CS_POINTER_VIRTUAL&&p.y<.5f);
 cs_pa_direct(&a,true,.1f,.2f);assert(!sample(&a).down);p=sample(&a);assert(p.owner==CS_POINTER_DIRECT&&p.x==.1f&&p.y==.2f);
 cs_pa_direct(&a,true,.2f,.3f);p=sample(&a);assert(p.owner==CS_POINTER_DIRECT&&p.x==.2f);
 cs_pa_virtual(&a,0,-1,true,.1);assert(sample(&a).owner==CS_POINTER_DIRECT);
 cs_pa_direct(&a,false,0,0);assert(!sample(&a).down);assert(!sample(&a).down); // old held pointer must never resurrect
 cs_pa_virtual(&a,0,0,false,0);cs_pa_virtual(&a,0,0,true,0);assert(sample(&a).owner==CS_POINTER_VIRTUAL);
 cs_pa_cancel_virtual(&a);assert(!sample(&a).down);
 // Quick direct tap: guest sees a full down then up even if poll was late.
 cs_pa_direct(&a,true,.4f,.6f);cs_pa_direct(&a,false,0,0);p=sample(&a);assert(p.owner==CS_POINTER_DIRECT&&p.x==.4f);assert(!sample(&a).down);
 // Cancelled pre-poll touches do not replay.
 cs_pa_direct(&a,true,.4f,.6f);cs_pa_cancel_direct(&a);assert(!sample(&a).down);
 // Quick virtual click similarly retained; pending direct wins before a poll.
 cs_pa_virtual(&a,0,0,true,0);cs_pa_virtual(&a,0,0,false,0);assert(sample(&a).owner==CS_POINTER_VIRTUAL);assert(!sample(&a).down);
 cs_pa_virtual(&a,0,0,true,0);cs_pa_virtual(&a,0,0,false,0);
 cs_pa_direct(&a,true,.8f,.7f);cs_pa_direct(&a,false,0,0);assert(sample(&a).owner==CS_POINTER_DIRECT);assert(!sample(&a).down);
 // Two distinct real contacts require release even if guest only polls after the second starts.
 cs_pa_direct(&a,true,.3f,.2f);assert(sample(&a).down);cs_pa_direct(&a,false,0,0);cs_pa_direct(&a,true,.7f,.8f);
 assert(!sample(&a).down);assert(sample(&a).x==.7f);
 // Physical pointer button down while real finger holds cannot activate on finger-up.
 cs_pa_virtual(&a,0,0,true,0);cs_pa_direct(&a,false,0,0);assert(!sample(&a).down);assert(!sample(&a).down);
 cs_pa_virtual(&a,0,0,false,0);cs_pa_virtual(&a,0,0,true,0);assert(sample(&a).down);
 cs_pa_clear(&a);assert(!sample(&a).down);cs_pa_virtual(&a,0,0,true,.1);assert(!sample(&a).down);
 cs_pa_virtual(&a,0,0,false,0);cs_pa_virtual(&a,0,0,true,0);assert(sample(&a).down);
 cs_pa_virtual(&a,1,0,true,1000);assert(a.cursorX<1);
 cs_pa_virtual(&a,NAN,INFINITY,false,INFINITY);assert(!sample(&a).down);
 for(int i=0;i<100;i++)cs_pa_virtual(&a,1,-1,false,.1);
 assert(a.cursorX<1&&a.cursorY<1&&!sample(&a).down);
 puts("PASS pointer motion, direct priority, ownership release, quick taps, lifecycle, cancellation, bounds");
 return 0;
}

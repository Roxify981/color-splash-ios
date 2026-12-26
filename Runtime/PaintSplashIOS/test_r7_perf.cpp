#include "CSHostPresentGap.hpp"
#include "../../PaintSplashDisplay/iOS/CSVideoRequestGate.hpp"
#include <cassert>
#include <iostream>
int main(){
 csios::VideoRequestGate g;unsigned n=0;
 for(unsigned i=0;i<10000;i++)n+=g.accept(30,100,120,1);
 n+=g.accept(30,125,120,1);n+=g.accept(60,125,120,1);n+=g.accept(60,125,60,1);
 g.reset();n+=g.accept(60,125,60,1);assert(n==5);
 csios::HostPresentGap gaps;csios::HostPresentSummary s;uint64_t t=0;
 auto on=[&](){return gaps.sample([&](){return t;},s);};
 assert(!on());gaps.setActive(true);assert(!on());
 for(unsigned i=0;i<99;i++){t+=30;assert(!on());}
 t+=260;assert(!on());for(unsigned i=0;i<400;i++){t+=30;if(on())break;}
 // Threshold exact data from the first emitted aggregate.
 assert(s.samples>0&&s.maxms==260&&s.over50==1&&s.over100==1&&s.over250==1&&s.p99ms<=31);
 gaps.setActive(false);t+=20000;assert(!on());gaps.setActive(true);assert(!on());
 for(unsigned i=0;i<500;i++){t+=30;bool ready=on();if(i<499)assert(!ready);else assert(ready);}
 assert(s.samples==500&&s.maxms==30&&!s.over50&&!s.over100&&!s.over250);
 // Try-lock path never blocks even on reentrant/directly overlapping sample.
 gaps.setActive(false);gaps.setActive(true);t+=30;
 assert(!gaps.sample([&](){assert(!on());return t;},s));
 for(unsigned i=0;i<500;i++){t+=30;on();}
 assert(s.maxms==30);
 std::cout<<"PASS: dedup 10000 repeated configurations, changed FPS/scale/Hz/reset, long frame histogram, background reset and nonblocking overlap\n";
}

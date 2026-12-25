#include "CSIOSSurfaceLifecycle.hpp"
#include <cassert>
#include <cstdio>
int main() {
    cs_ios::SurfaceActivity active;
    assert(!active.active());
    active.setWindowAttached(true);assert(!active.active()&&active.needsLayout());
    active.confirmLayout(true);assert(active.active());
    active.setWindowAttached(false);assert(!active.active());
    // UIKit reattachment does not need a second app activation callback;
    // but must await THIS attachment's actual layout, even at the same size.
    active.setWindowAttached(true);assert(!active.active()&&active.needsLayout());
    active.confirmLayout(true);assert(active.active());
    active.windowChanged(true);assert(!active.active()&&active.needsLayout());
    active.confirmLayout(true);assert(active.active()); // direct window migration
    active.confirmLayout(false);assert(!active.active()&&active.needsLayout());
    active.confirmLayout(true);assert(active.active()); // positive geometry returns
    active.setHostActive(false);assert(!active.active());
    active.setWindowAttached(false);active.setWindowAttached(true);
    active.confirmLayout(true);assert(!active.active()); // app still inactive
    active.setHostActive(true);assert(active.active());

    using E=cs_ios::PixelExtent;
    const E variable{UINT32_MAX,UINT32_MAX}, minimum{16,16},maximum{4096,4096};
    auto e=cs_ios::selectSwapchainExtent(0,variable,minimum,maximum);assert(e.width==0&&e.height==0);
    e=cs_ios::selectSwapchainExtent(0,E{2752,2064},minimum,maximum);assert(e.width==0&&e.height==0);
    const auto valid=cs_ios::packWindowExtent(2752,2064);
    assert(valid&&cs_ios::packWindowExtent(0,2064)==0&&cs_ios::packWindowExtent(65536,2064)==0);
    e=cs_ios::selectSwapchainExtent(valid,variable,minimum,maximum);assert(e.width==2752&&e.height==2064);
    e=cs_ios::selectSwapchainExtent(valid,E{1234,567},minimum,maximum);assert(e.width==1234&&e.height==567);
    e=cs_ios::selectSwapchainExtent(valid,E{0,0},minimum,maximum);assert(e.width==0&&e.height==0);
    e=cs_ios::selectSwapchainExtent(valid,variable,E{5000,1},maximum);assert(e.width==0&&e.height==0);
    e=cs_ios::selectSwapchainExtent(cs_ios::packWindowExtent(1,5000),variable,minimum,maximum);
    assert(e.width==16&&e.height==4096);
    auto s=cs_ios::screenTransition(false,120,120);assert(!s.replaceTimeline&&!s.changeCadence);
    s=cs_ios::screenTransition(true,120,120);assert(s.replaceTimeline&&!s.changeCadence);
    s=cs_ios::screenTransition(false,120,60);assert(s.replaceTimeline&&s.changeCadence);
    s=cs_ios::screenTransition(true,60,120);assert(s.replaceTimeline&&s.changeCadence);
    std::puts("PASS iPad surface detach/reattach, host inactivity, invalid drawable extent, and screen timeline/cadence transitions");
}

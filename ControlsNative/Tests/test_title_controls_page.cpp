#include "CSTitleControlsPage.hpp"
#include "CSIOSNativeTitlePage.h"
#include <cassert>
#include <cmath>
#include <string>
using namespace csios;
static bool hints=false;static unsigned hintWrites=0;
extern "C" bool cs_ios_battle_hints_enabled() noexcept{return hints;}
extern "C" void cs_ios_set_battle_hints(bool v) noexcept{hints=v;++hintWrites;}
static CSControlsRequest take(uint32_t op){
    CSControlsRequest r{};assert(cs_controls_take(&r)&&r.operation==op);return r;
}
static void reply(const CSControlsRequest&r,uint32_t status=CS_CM_OK){
    assert(cs_controls_respond(r.generation,r.request,status,nullptr,0));
}
static void snapshot(const CSControlsRequest&r,double x=.5,bool visible=true){
    auto t=cs_title_control_rows_begin(r.generation,r.request,1);assert(t);
    for(unsigned i=0;i<29;++i){std::string label="Action "+std::to_string(i);
        assert(cs_title_control_rows_put(t,i,label.c_str(),"[(]","X","[(]",2,1,visible,x,.5,48));}
    assert(cs_title_control_rows_put_device(t,0,"01234567-89AB-CDEF-0123-456789ABCDEF","Test pad","Generic"));
    assert(cs_title_control_rows_commit(t));reply(r);
}
int main(){
    TitlePageGate gate;TitleControlsPage page(gate);
    assert(!page.openVerifiedTitlePage(0));assert(!page.openVerifiedTitlePage(5));
    const auto g=cs_native_title_page_begin(CS_NATIVE_TITLE_CONTROLS);assert(g&&page.openVerifiedTitlePage(g));
    auto o=take(CS_CM_OPEN);reply(o);page.poll(g);
    auto s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.presentation().labels[0]=="Keyboard");
    assert(page.presentation().labels[3]=="Battle hints: OFF"&&page.presentation().enabled[3]);
    assert(page.activate(g+1,NativeControlSlot::Secondary0)==ControlPageResult::inactive&&hintWrites==0);
    assert(page.activate(g,NativeControlSlot::Secondary0)==ControlPageResult::handled);
    assert(hints&&hintWrites==1&&page.presentation().labels[3]=="Battle hints: ON");
    assert(page.activate(g,NativeControlSlot::Secondary0)==ControlPageResult::handled);
    assert(!hints&&hintWrites==2&&page.presentation().labels[3]=="Battle hints: OFF");
    assert(page.activate(g+1,NativeControlSlot::Primary0)==ControlPageResult::inactive);
    assert(page.activate(g,NativeControlSlot::Primary0)==ControlPageResult::handled); // keyboard
    assert(page.presentation().detail=="[(] +1");
    assert(page.presentation().labels[3]=="Previous");
    assert(page.activate(g,NativeControlSlot::Secondary0)==ControlPageResult::handled&&hintWrites==2);
    assert(page.activate(g,NativeControlSlot::Secondary1)==ControlPageResult::handled);
    assert(page.activate(g,NativeControlSlot::Secondary1)==ControlPageResult::handled);
    assert(page.activate(g,NativeControlSlot::Primary0)==ControlPageResult::handled);
    auto k=take(CS_CM_CAPTURE_KEY);assert(k.action==1&&k.flags==0);reply(k,CS_CM_PENDING);page.poll(g);
    assert(page.presentation().labels[5]=="Cancel");
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::handled);auto cancel=take(CS_CM_CANCEL_CAPTURE);
    reply(k,CS_CM_CANCELLED);reply(cancel);page.poll(g);
    assert(page.activate(g,NativeControlSlot::Primary1)==ControlPageResult::handled);k=take(CS_CM_CAPTURE_KEY);assert(k.flags==1);
    reply(k,CS_CM_PENDING);reply(k,CS_CM_CAPTURED);page.poll(g);s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.activate(g,NativeControlSlot::Primary2)==ControlPageResult::handled);auto clear=take(CS_CM_CLEAR_KEY);reply(clear);page.poll(g);
    s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::handled);
    assert(page.activate(g,NativeControlSlot::Primary1)==ControlPageResult::handled); // devices
    page.poll(g);s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.presentation().detail.find("Test pad")!=std::string::npos);
    assert(page.activate(g,NativeControlSlot::Primary0)==ControlPageResult::handled);
    auto dev=take(CS_CM_SELECT_CONTROLLER);assert(std::string(dev.controller)=="01234567-89AB-CDEF-0123-456789ABCDEF");reply(dev);page.poll(g);
    s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.activate(g,NativeControlSlot::Primary0)==ControlPageResult::handled);auto c=take(CS_CM_CAPTURE_CONTROLLER);reply(c,CS_CM_CAPTURED);page.poll(g);
    s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::handled);
    page.poll(g);s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::handled);
    assert(page.activate(g,NativeControlSlot::Primary2)==ControlPageResult::handled); // touch
    assert(page.activate(g,NativeControlSlot::Primary0)==ControlPageResult::handled);
    auto touch=take(CS_CM_SET_TOUCH);assert(touch.flags==0);reply(touch);page.poll(g);s=take(CS_CM_SNAPSHOT);snapshot(s,.5,false);page.poll(g);
    assert(page.activate(g,NativeControlSlot::Primary2)==ControlPageResult::handled);
    assert(page.activate(g,NativeControlSlot::Secondary1)==ControlPageResult::handled);
    touch=take(CS_CM_SET_TOUCH);assert(std::abs(touch.x-.51)<1e-9);reply(touch);page.poll(g);s=take(CS_CM_SNAPSHOT);snapshot(s,.51,false);page.poll(g);
    assert(page.setTouchGeometry(g,27,true,.765,.321,55.5));touch=take(CS_CM_SET_TOUCH);assert(touch.action==27&&touch.x==.765);reply(touch);page.poll(g);s=take(CS_CM_SNAPSHOT);snapshot(s);page.poll(g);
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::handled); // done adjusting
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::handled); // kind
    assert(page.activate(g,NativeControlSlot::OK)==ControlPageResult::backRoot);
    take(CS_CM_CLOSE);assert(!cs_controls_is_active(g));cs_native_title_page_end(g,CS_NATIVE_TITLE_CONTROLS);
    assert(page.activate(g,NativeControlSlot::Primary0)==ControlPageResult::inactive);
    const auto h=cs_native_title_page_begin(CS_NATIVE_TITLE_CONTROLS);assert(h>g&&page.openVerifiedTitlePage(h));take(CS_CM_OPEN);cs_native_title_page_invalidate();gate.invalidate();page.invalidatePage();assert(!cs_controls_is_active(h));
}

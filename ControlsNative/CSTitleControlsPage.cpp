#include "CSTitleControlsPage.hpp"
#include "CSIOSNativeTitlePage.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
extern "C" bool cs_ios_battle_hints_enabled() noexcept;
extern "C" void cs_ios_set_battle_hints(bool) noexcept;
namespace csios {
namespace {
// Bound by the verified native dialog's 32-byte header/detail fields.
// Preserve complete UTF-8 only (never split a codepoint at the native UI cap).
std::string shortLabel(const std::string& s,size_t max){
    if(s.size()<=max)return s;
    if(max<3)return {};
    size_t e=max-3;
    while(e>0&&(static_cast<unsigned char>(s[e])&0xc0)==0x80)--e;
    return s.substr(0,e)+"...";
}
std::string primaryBinding(const std::string& raw,size_t count){
    if(!count||raw.empty())return "Unbound";
    // Verified title has universal Cross, other PS shapes only in one
    // stock font. The generic native Settings pane keeps readable labels.
    std::string s=raw;
    if(s=="\xe2\x9c\x95")s="\xc3\x97";
    else if(s=="\xe2\x97\x8b")s="Circle";else if(s=="\xe2\x96\xa1")s="Square";else if(s=="\xe2\x96\xb3")s="Triangle";
    else if(s=="\xe2\x86\x91")s="Up";else if(s=="\xe2\x86\x93")s="Down";else if(s=="\xe2\x86\x90")s="Left";else if(s=="\xe2\x86\x92")s="Right";
    std::string more=count>1?" +"+std::to_string(count-1):"";
    if(more.size()>=31)more=" +more";
    return shortLabel(s,31-more.size())+more;
}
std::string percent(double n){return std::to_string(static_cast<int>(std::lround(n*100)));}

}
bool TitleControlsPage::send(uint32_t op,const NativeControlRow* touch,const NativeControlDevice* controller,bool append){
    if(next_==UINT64_MAX||!page_||pending_)return false;
    CSControlsRequest q{};q.generation=page_;q.request=++next_;q.operation=op;q.action=row_;q.flags=append?1u:0u;
    if(touch){q.action=touch->action;q.flags=touch->visible?1u:0u;q.x=touch->x;q.y=touch->y;q.diameter=touch->diameter;}
    if(controller){if(controller->uuid.size()!=36)return false;std::memcpy(q.controller,controller->uuid.data(),36);}
    if(!cs_controls_submit(&q))return false;
    if(op==CS_CM_CAPTURE_KEY||op==CS_CM_CAPTURE_CONTROLLER)capture_=q.request;
    else pending_=Pending{q.request,op};
    return true;
}
bool TitleControlsPage::openVerifiedTitlePage(uint64_t fresh){
    if(!cs_native_title_page_active(fresh,CS_NATIVE_TITLE_CONTROLS)||!gate_.open(fresh,TitlePageKind::controls))return false;
    page_=fresh;next_=capture_=0;pending_.reset();rows_.reset();view_=View::kind;row_=0;device_=0;adjusting_=dirty_=false;
    status_="Loading controls";
    if(!send(CS_CM_OPEN)){gate_.close(fresh,TitlePageKind::controls);page_=0;return false;}return true;
}
void TitleControlsPage::closeTitlePage(uint64_t page){
    if(page_!=page||!page_)return;
    // Close invalidates an outstanding capture/command at the mailbox.
    pending_.reset();const bool sent=send(CS_CM_CLOSE);(void)sent;
    if(cs_controls_is_active(page))cs_controls_invalidate(); // fail closed if transport rejected
    gate_.close(page,TitlePageKind::controls);page_=capture_=0;pending_.reset();rows_.reset();dirty_=adjusting_=false;
}
void TitleControlsPage::invalidatePage(){
    if(page_)closeTitlePage(page_);
}
void TitleControlsPage::handle(const CSControlsReply& r){
    if(r.generation!=page_)return;
    if(capture_&&r.request==capture_){
        if(r.code==CS_CM_PENDING){status_="Press your desired input";return;}
        capture_=0;
        status_=r.code==CS_CM_CAPTURED?"Binding saved":r.code==CS_CM_CANCELLED?"Capture cancelled":"Binding not changed";
        if(r.code==CS_CM_CAPTURED)dirty_=true;
        return;
    }
    if(!pending_||r.request!=pending_->id)return;
    const auto op=pending_->op;pending_.reset();
    if(r.code!=CS_CM_OK){if(op==CS_CM_SNAPSHOT)dirty_=false;status_="Unable to change controls";return;}
    if(op==CS_CM_OPEN){dirty_=true;return;}
    if(op==CS_CM_SNAPSHOT){
        auto data=nativeControlRows(page_,r.request);
        if(!data){dirty_=false;status_="Controls data unavailable";return;}
        rows_=std::move(data);dirty_=false;
        if(device_>=rows_->devices.size())device_=0;
        if(status_=="Loading controls")status_.clear();
        return;
    }
    if(op==CS_CM_SELECT_CONTROLLER){view_=View::controller;row_=0;dirty_=true;status_="Controller selected";return;}
    if(op==CS_CM_CANCEL_CAPTURE){if(capture_){capture_=0;status_="Capture cancelled";}return;}
    if(op==CS_CM_SET_TOUCH||op==CS_CM_CLEAR_KEY||op==CS_CM_CLEAR_CONTROLLER){dirty_=true;status_="Saved";}
}
void TitleControlsPage::poll(uint64_t page){
    if(page!=page_||!gate_.active(page,TitlePageKind::controls)||!cs_native_title_page_active(page,CS_NATIVE_TITLE_CONTROLS))return;
    // Drain only the current checked title page's response queue. Buffer-size
    // preflight is nonconsuming; payload is not parsed by guest code.
    for(unsigned i=0;i<16;++i){
        CSControlsReply r{};uint32_t rc=cs_controls_take_reply(&r,nullptr,0);
        if(rc==CS_CM_EMPTY)break;
        if(rc==CS_CM_BUFFER_SMALL){
            if(r.bytes>1024*1024){status_="Controls data too large";break;}
            std::vector<char> bytes(r.bytes);
            rc=cs_controls_take_reply(&r,bytes.data(),bytes.size());
        }
        if(rc!=CS_CM_GOT)break;
        handle(r);
    }
    if(dirty_&&!busy()&&!send(CS_CM_SNAPSHOT)){status_="Unable to refresh controls";dirty_=false;}
}
void TitleControlsPage::navigate(int delta){
    if(view_==View::devices){
        const size_t n=rows_?rows_->devices.size():0;
        if(n)device_=(device_+n+(delta<0?n-1:1))%n;
    }else row_=static_cast<unsigned>((row_+29+(delta<0?28:1))%29);
}
bool TitleControlsPage::touchChange(NativeControlRow r){
    return send(CS_CM_SET_TOUCH,&r);
}
bool TitleControlsPage::setTouchGeometry(uint64_t page,uint32_t action,bool visible,double x,double y,double diameter){
    if(!gate_.active(page,TitlePageKind::controls)||!cs_native_title_page_active(page,CS_NATIVE_TITLE_CONTROLS)||page!=page_||view_!=View::touch||!rows_||busy()||action>=29||
       !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(diameter)||x<0||x>1||y<0||y>1||diameter<44||diameter>96)return false;
    auto r=rows_->rows[action];r.visible=visible;r.x=x;r.y=y;r.diameter=diameter;return touchChange(std::move(r));
}
ControlPageResult TitleControlsPage::activate(uint64_t page,NativeControlSlot slot){
    if(page!=page_||!gate_.active(page,TitlePageKind::controls)||!cs_native_title_page_active(page,CS_NATIVE_TITLE_CONTROLS))return ControlPageResult::inactive;
    if(capture_){
        if(slot==NativeControlSlot::OK&&!pending_)return send(CS_CM_CANCEL_CAPTURE)?ControlPageResult::handled:ControlPageResult::rejected;
        return ControlPageResult::busy;
    }
    if(slot==NativeControlSlot::OK){
        if(view_==View::kind){closeTitlePage(page);return ControlPageResult::backRoot;}
        if(busy())return ControlPageResult::busy;
        if(adjusting_){adjusting_=false;return ControlPageResult::handled;}
        if(view_==View::controller){view_=View::devices;device_=0;dirty_=true;}
        else view_=View::kind;
        status_.clear();return ControlPageResult::handled;
    }
    if(busy()||dirty_||!rows_)return ControlPageResult::busy;
    if(view_==View::kind){
        if(slot==NativeControlSlot::Primary0)view_=View::keyboard;
        else if(slot==NativeControlSlot::Primary1){view_=View::devices;device_=0;dirty_=true;}
        else if(slot==NativeControlSlot::Primary2)view_=View::touch;
        else if(slot==NativeControlSlot::Secondary0){cs_ios_set_battle_hints(!cs_ios_battle_hints_enabled());return ControlPageResult::handled;}
        else return ControlPageResult::rejected;
        row_=0;status_.clear();return ControlPageResult::handled;
    }
    const bool prev=slot==NativeControlSlot::Secondary0,next=slot==NativeControlSlot::Secondary1;
    if(view_==View::devices){
        if(prev||next){navigate(prev?-1:1);return ControlPageResult::handled;}
        if(slot==NativeControlSlot::Primary1){dirty_=true;return ControlPageResult::handled;}
        if(slot==NativeControlSlot::Primary0&&device_<rows_->devices.size())
            return send(CS_CM_SELECT_CONTROLLER,nullptr,&rows_->devices[device_])?ControlPageResult::handled:ControlPageResult::rejected;
        return ControlPageResult::rejected;
    }
    if(prev||next){
        if(view_==View::touch&&adjusting_){
            auto r=rows_->rows[row_];const double d=prev?-1.:1.;
            if(field_==Field::x)r.x=std::clamp(r.x+d*0.01,0.,1.);
            if(field_==Field::y)r.y=std::clamp(r.y+d*0.01,0.,1.);
            if(field_==Field::size)r.diameter=std::clamp(r.diameter+d,44.,96.);
            return touchChange(std::move(r))?ControlPageResult::handled:ControlPageResult::rejected;
        }
        navigate(prev?-1:1);status_.clear();return ControlPageResult::handled;
    }
    if(view_==View::touch){
        if(slot==NativeControlSlot::Primary0){auto r=rows_->rows[row_];r.visible=!r.visible;return touchChange(std::move(r))?ControlPageResult::handled:ControlPageResult::rejected;}
        if(slot==NativeControlSlot::Primary1){field_=static_cast<Field>((static_cast<unsigned>(field_)+1)%3);return ControlPageResult::handled;}
        if(slot==NativeControlSlot::Primary2){adjusting_=!adjusting_;return ControlPageResult::handled;}
        return ControlPageResult::rejected;
    }
    const uint32_t captureOp=view_==View::keyboard?CS_CM_CAPTURE_KEY:CS_CM_CAPTURE_CONTROLLER;
    const uint32_t clearOp=view_==View::keyboard?CS_CM_CLEAR_KEY:CS_CM_CLEAR_CONTROLLER;
    if(slot==NativeControlSlot::Primary0||slot==NativeControlSlot::Primary1)
        return send(captureOp,nullptr,nullptr,slot==NativeControlSlot::Primary1)?ControlPageResult::handled:ControlPageResult::rejected;
    if(slot==NativeControlSlot::Primary2)return send(clearOp)?ControlPageResult::handled:ControlPageResult::rejected;
    return ControlPageResult::rejected;
}
ControlPagePresentation TitleControlsPage::presentation()const{
    ControlPagePresentation p;
    p.heading="Controls";p.detail=status_;p.labels={"Keyboard","Controller","Touch","Previous","Next","Back"};
    p.enabled={false,false,false,false,false,true};
    if(!page_)return p;
    if(capture_){p.heading="Remap controls";p.detail="Press the desired input";p.labels[5]="Cancel";p.enabled[5]=!pending_;return p;}
    if(!rows_)return p;
    const bool locked=busy()||dirty_;
    if(view_==View::kind){p.detail="Choose input type";p.labels[3]=cs_ios_battle_hints_enabled()?"Battle hints: ON":"Battle hints: OFF";p.labels[4]="";p.enabled={true,true,true,true,false,true};if(locked)p.enabled={false,false,false,false,false,true};return p;}
    if(view_==View::devices){
        p.heading="Choose controller";p.labels={"Select","Refresh","","Previous","Next","Back"};
        if(device_<rows_->devices.size()){
            const auto& d=rows_->devices[device_];const std::string count=" ("+std::to_string(device_+1)+"/"+std::to_string(rows_->devices.size())+")";
            p.detail=shortLabel(d.name,31-count.size())+count;
        }else p.detail="Connect a controller";
        p.enabled={device_<rows_->devices.size(),true,false,rows_->devices.size()>1,rows_->devices.size()>1,true};if(locked)p.enabled.fill(false);return p;
    }
    const auto& row=rows_->rows[row_];
    const std::string count=" ("+std::to_string(row_+1)+"/29)";
    p.heading=shortLabel(row.name,31-count.size())+count;
    p.enabled={true,true,true,true,true,true};
    if(view_==View::touch){
        p.detail=std::string(row.visible?"On":"Off")+" X"+percent(row.x)+" Y"+percent(row.y)+" Size"+std::to_string(static_cast<int>(std::lround(row.diameter)));
        const char* f=field_==Field::x?"X":field_==Field::y?"Y":"Size";
        p.labels={row.visible?"Hide":"Show",std::string("Field: ")+f,adjusting_?"Done":"Adjust",adjusting_?"-":"Previous",adjusting_?"+":"Next",adjusting_?"Done":"Back"};
    }else{
        p.detail=view_==View::keyboard?primaryBinding(row.keyboard,row.keyboardCount):primaryBinding(row.controller,row.controllerCount);p.labels={"Replace","Add","Clear","Previous","Next","Back"};
    }
    if(!status_.empty()&&p.detail.size()+status_.size()+3<=31)p.detail+=" | "+status_;
    if(locked)p.enabled.fill(false);
    return p;
}
}

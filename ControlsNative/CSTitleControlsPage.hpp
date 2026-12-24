#pragma once
#include "CSControlsMailbox.h"
#include "CSTitleControlRows.h"
#include "CSTitlePageGate.hpp"
#include <array>
#include <optional>
#include <string>
namespace csios {
enum class NativeControlSlot:uint8_t {Primary0,Primary1,Primary2,Secondary0,Secondary1,OK};
enum class ControlPageResult:uint8_t {handled,backRoot,inactive,busy,rejected};
struct ControlPagePresentation {
    std::string heading,detail;
    std::array<std::string,6> labels;
    std::array<bool,6> enabled{};
};
class TitleControlsPage final {
    enum class View:uint8_t {kind,devices,keyboard,controller,touch};
    enum class Field:uint8_t {x,y,size};
    struct Pending{uint64_t id;uint32_t op;};
    TitlePageGate& gate_;
    uint64_t page_=0,next_=0,capture_=0;
    std::optional<Pending> pending_;
    View view_=View::kind;
    Field field_=Field::x;
    unsigned row_=0;size_t device_=0;
    bool adjusting_=false,dirty_=false;
    std::shared_ptr<const NativeControlRowsSnapshot> rows_;
    std::string status_;
    bool send(uint32_t op,const NativeControlRow* touch=nullptr,const NativeControlDevice* controller=nullptr,bool append=false);
    void handle(const CSControlsReply& reply);
    void navigate(int delta);
    bool touchChange(NativeControlRow row);
    bool busy()const noexcept{return pending_.has_value()||capture_!=0;}
public:
    explicit TitleControlsPage(TitlePageGate& gate):gate_(gate){}
    bool openVerifiedTitlePage(uint64_t fresh);
    void closeTitlePage(uint64_t page);
    void invalidatePage();
    void poll(uint64_t page);
    ControlPageResult activate(uint64_t page,NativeControlSlot slot);
    // For verified native drag/position callbacks, allows full normalized geometry.
    bool setTouchGeometry(uint64_t page,uint32_t action,bool visible,double x,double y,double diameter);
    ControlPagePresentation presentation()const;
};
}

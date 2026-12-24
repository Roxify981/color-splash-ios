#pragma once
#include <cstdint>
namespace csios {
enum class TitlePageKind : uint8_t { none, video, mods, controls };
// One shared instance per actual title menu session owner. Only the verified
// guest page lifecycle issues IDs. This rejects stale/cross-page events, but
// does not discover or create guest UI automatically.
class TitlePageGate final {
    uint64_t current_ = 0, last_ = 0;
    TitlePageKind kind_ = TitlePageKind::none;
public:
    bool open(uint64_t fresh,TitlePageKind kind) noexcept {
        if(!fresh || current_ || fresh <= last_ || kind==TitlePageKind::none) return false;
        current_=last_=fresh;kind_=kind;return true;
    }
    void close(uint64_t page,TitlePageKind kind) noexcept {
        if(active(page,kind)) invalidate();
    }
    void invalidate() noexcept { current_=0;kind_=TitlePageKind::none; }
    bool active(uint64_t page,TitlePageKind kind) const noexcept {
        return page && page==current_ && kind==kind_;
    }
};
}

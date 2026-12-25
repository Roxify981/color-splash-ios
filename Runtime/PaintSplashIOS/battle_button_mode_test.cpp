#include "CSBattleButtonMode.hpp"
#include <cassert>
using csios::BattleButtonMode;

struct State {
    uint8_t marker;
    uint32_t type;
    unsigned savedMarker;
    unsigned savedType;
    void apply(BattleButtonMode::Edit e) {
        if (e.change) { marker = e.marker; type = e.type; }
    }
};

int main() {
    BattleButtonMode mode;
    State s{2,0,2,0};
    const uint32_t owner=1234, next=5678;
    // The verified upstream chosen-mode case normally never enables buttons.
    // Touch-only and out-of-battle (eligible=false) must retain that mode.
    s.apply(mode.before(owner,s.marker,s.type,false));
    s.apply(mode.after(owner,s.marker,s.type,false));
    assert(s.marker==2 && s.type==0);
    // Hardware in actual off-TV battle: temporarily make the existing guest
    // button controls usable, never change the saved/copy configuration.
    s.apply(mode.before(owner,s.marker,s.type,true));
    s.apply(mode.after(owner,s.marker,s.type,true));
    assert(s.marker==1 && s.type==1 && s.savedMarker==2 && s.savedType==0);
    assert(!mode.before(owner,s.marker,s.type,true).change);
    assert(!mode.after(owner,s.marker,s.type,true).change);
    // Disconnect, touchscreen profile, or battle exit restores the native
    // touch choice. It does not synthesize input or touch any held buttons.
    s.apply(mode.before(owner,s.marker,s.type,false));
    assert(s.marker==2 && s.type==0 && s.savedMarker==2 && s.savedType==0);
    // Native change during the override wins: do not write over new settings.
    s.apply(mode.after(owner,s.marker,s.type,true));
    s.marker=2;s.type=3;
    assert(!mode.before(owner,s.marker,s.type,false).change);
    assert(!mode.after(owner,s.marker,s.type,true).change);
    // Another already-button-enabled owner doesn't inherit an old restore.
    s.marker=2;s.type=0;
    s.apply(mode.after(owner,s.marker,s.type,true));
    assert(!mode.before(next,1,1,false).change);
    assert(!mode.after(next,1,1,true).change);
    assert(!mode.after(0,2,0,true).change);
    // After a save-state reload or missing live object, old ownership is gone.
    s.apply(mode.after(owner,2,0,true));
    mode.reset();
    assert(!mode.before(owner,1,1,false).change);
    // No side effects for unknown markers or for the original default handling.
    assert(!mode.after(owner,0,0,true).change);
    assert(!mode.after(owner,7,0,true).change);
    assert(!mode.after(owner,2,1,true).change);
}

#include "../CSTitleModActions.hpp"
#include <cassert>
#include <cstdio>
using namespace csios;
struct Backend final : NativeModTarget {
    uint64_t latest=0;
    ModAction action=ModAction::none;
    unsigned calls=0;
    ModInfo info{ModCompatibility::needsConversion,false};
    bool allow=true;
    ModInfo inspect(ModId id) const noexcept override { return id==9 ? info : ModInfo{}; }
    bool record(uint64_t op,ModAction a) noexcept { latest=op;action=a;++calls;return allow; }
    bool scanDroppedAtSafePoint(uint64_t op) noexcept override { return record(op,ModAction::scanDropped); }
    bool chooseFiles(uint64_t op) noexcept override { return record(op,ModAction::importFromFiles); }
    bool importDiscovered(uint64_t op,ModId id) noexcept override { assert(id==42); return record(op,ModAction::importDiscovered); }
    bool confirmImportTarget(uint64_t op,bool accept) noexcept override { assert(op==latest && accept); ++calls; return allow; }
    bool convert(uint64_t op,ModId mod) noexcept override { assert(mod==9); return record(op,ModAction::convertOnce); }
    bool changeOverlay(uint64_t op,ModId mod,ModAction a) noexcept override { assert(mod==9);return record(op,a); }
};
int main() {
    Backend back;
    TitlePageGate shared;
    TitleModActions m(back,shared);
    assert(m.activate(2,ModAction::importFromFiles)==ModRequest::inactive && back.calls==0);
    assert(m.scanAtSafePoint()==ModRequest::accepted);
    const auto automatic=m.operation().token;
    assert(m.operation().progress==ModProgress::discoveringDropped);
    assert(!m.complete(automatic,ModCompletion::converted));
    assert(m.complete(automatic,ModCompletion::queuedForReload));
    assert(back.action==ModAction::scanDropped);
    back.calls=0;
    assert(shared.open(1,TitlePageKind::video));
    assert(!m.openVerifiedTitlePage(2));
    shared.close(1,TitlePageKind::video);
    assert(m.openVerifiedTitlePage(2));
    assert(m.activate(2,ModAction::enable,9)==ModRequest::unavailable);
    assert(m.activate(2,ModAction::importFromFiles)==ModRequest::accepted);
    uint64_t picker=m.operation().token;
    assert(m.operation().progress==ModProgress::choosingFile && back.calls==1);
    assert(m.activate(2,ModAction::importFromFiles)==ModRequest::busy);
    assert(!m.complete(picker,ModCompletion::imported)); // did not choose a file
    m.invalidatePage(); // Files app took foreground
    assert(m.didSelectFiles(picker));
    assert(m.requireTargetConfirmation(picker));
    assert(!m.complete(picker,ModCompletion::imported));
    assert(!m.confirmTarget(2,picker,true));
    assert(m.activate(2,ModAction::convertOnce,9)==ModRequest::inactive);
    assert(!m.openVerifiedTitlePage(2));
    assert(m.openVerifiedTitlePage(3));
    assert(m.confirmTarget(3,picker,true));
    assert(!m.confirmTarget(3,picker,true));
    assert(m.complete(picker,ModCompletion::requiresExplicitConversion));
    assert(back.calls==2); // import + explicit native confirmation, no auto convert/enable
    assert(m.activate(3,ModAction::convertOnce,9)==ModRequest::accepted);
    uint64_t convert=m.operation().token;
    assert(convert!=picker && !m.complete(picker,ModCompletion::failed));
    assert(!m.complete(convert,ModCompletion::applied));
    back.info.compatibility=ModCompatibility::ready;
    assert(m.complete(convert,ModCompletion::converted));
    assert(m.activate(3,ModAction::convertOnce,9)==ModRequest::unchanged);
    assert(m.activate(3,ModAction::enable,9)==ModRequest::accepted);
    uint64_t enable=m.operation().token;
    assert(m.complete(enable,ModCompletion::queuedForReload));
    assert(m.lastResult().completion==ModCompletion::queuedForReload);
    back.info.pendingOverlayChange=true;
    assert(m.activate(3,ModAction::enable,9)==ModRequest::busy);
    assert(m.activate(3,ModAction::disable,9)==ModRequest::accepted);
    assert(m.complete(m.operation().token,ModCompletion::queuedForReload));
    back.info.pendingOverlayChange=false; back.info.preference=ModPreference::userDisabled;
    back.info.enabled=false;
    assert(m.activate(3,ModAction::disable,9)==ModRequest::unchanged);
    assert(m.activate(3,ModAction::enable,9)==ModRequest::accepted);
    assert(m.complete(m.operation().token,ModCompletion::applied));
    back.info.preference=ModPreference::userEnabled; back.info.enabled=true;
    assert(m.activate(3,ModAction::enable,9)==ModRequest::unchanged);
    assert(m.activate(3,ModAction::moveEarlier,9)==ModRequest::accepted);
    assert(m.complete(m.operation().token,ModCompletion::applied));
    assert(m.activate(3,ModAction::importDiscovered,0)==ModRequest::unavailable);
    assert(m.activate(3,ModAction::importDiscovered,42)==ModRequest::accepted);
    assert(m.operation().progress==ModProgress::importing);
    assert(m.complete(m.operation().token,ModCompletion::imported));
    back.allow=false; assert(m.activate(3,ModAction::disable,9)==ModRequest::rejected);
    assert(m.operation().action==ModAction::none);
    m.closeTitlePage(3);
    assert(m.activate(3,ModAction::importFromFiles)==ModRequest::inactive);
    puts("PASS: native page lifecycle; explicit Files import; stale completions rejected; manual conversion choice; auto drop scan; persistent opt-out; cached conversion not repeated; reload status");
}

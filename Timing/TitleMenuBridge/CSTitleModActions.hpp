#pragma once
#include "CSTitlePageGate.hpp"
#include <cstdint>
#include <limits>

namespace csios {
// UI row identity maps to a backend-installed immutable mod ID, never a path.
using ModId = uint64_t;
enum class ModCompatibility : uint8_t { missing, incompatible, needsConversion, ready };
enum class ModPreference : uint8_t { defaultUse, userEnabled, userDisabled };
enum class ModCatalogStatus : uint8_t { idle, validating, converting, needsReview, queuedForReload, active, disabled, failed };
struct ModInfo {
    ModCompatibility compatibility = ModCompatibility::missing;
    bool enabled = false;
    bool pendingOverlayChange = false;
    ModPreference preference = ModPreference::defaultUse;
    ModCatalogStatus status = ModCatalogStatus::idle;
};
enum class ModAction : uint8_t { none, scanDropped, importFromFiles, importDiscovered, convertOnce, enable, disable, moveEarlier, moveLater };
enum class ModRequest : uint8_t { accepted, inactive, busy, unavailable, unchanged, rejected };
enum class ModProgress : uint8_t { idle, discoveringDropped, choosingFile, importing, confirmingTarget, cancelling, converting, applyingAtSafePoint };
enum class ModCompletion : uint8_t { none, scanned, imported, requiresExplicitConversion, cancelled, converted, applied, queuedForReload, failed };
struct ModOperation {
    uint64_t token=0;
    ModAction action=ModAction::none;
    ModId mod=0;
    ModProgress progress=ModProgress::idle;
};
struct ModLastResult {
    uint64_t token=0;
    ModAction action=ModAction::none;
    ModId mod=0;
    ModCompletion completion=ModCompletion::none;
};
class NativeModTarget {
public:
    virtual ~NativeModTarget()=default;
    virtual ModInfo inspect(ModId) const noexcept=0;
    // Host safe-point/resume scan of the app-owned Files drop folder only.
    // Backend bounds discovery, validates title/format/data, may automatically
    // convert a compatible drop with its trusted converter, respects persisted
    // userDisabled, and publishes only at the next safe resource reload.
    // The scan updates authoritative per-pack status; no native page is required.
    virtual bool scanDroppedAtSafePoint(uint64_t op) noexcept=0;
    // Backend must present the system Files picker on the iOS main thread ONLY
    // after a user explicitly selected Import in the real title menu.
    virtual bool chooseFiles(uint64_t op) noexcept=0;
    // User selected an explicit candidate discovered in the app-owned Files
    // drop folder. Validate opaque ID anew; never interpret it as a path.
    virtual bool importDiscovered(uint64_t op,ModId candidate) noexcept=0;
    // Bare packs without title metadata require explicit confirmation in the
    // genuine game menu; rejection cancels staging. Backend still validates.
    virtual bool confirmImportTarget(uint64_t op,bool accept) noexcept=0;
    // Starts explicit one-time compatible asset conversion/cache. No code
    // generation, protected game reconstruction, executable overlays or keys.
    virtual bool convert(uint64_t op,ModId mod) noexcept=0;
    // Enable/disable or change precedence after revalidation, at the appropriate
    // reload/scene barrier. Persist explicit user disable even if this pack isn't
    // active yet; it overrides queued auto activation. Preserve prior snapshot on failure.
    virtual bool changeOverlay(uint64_t op,ModId mod,ModAction action) noexcept=0;
};

// Native page actions + async job identity only. Files import, catalog,
// license/format check, conversion cache, and overlay publication are implemented
// by the backend. Call on a single serial settings owner. Backend callbacks are
// marshaled back here; backend methods must not re-enter synchronously.
class TitleModActions final {
    NativeModTarget& target_;
    TitlePageGate& gate_;
    uint64_t next_=0;
    ModOperation pending_{};
    ModLastResult last_{};

    bool idle() const noexcept { return pending_.action==ModAction::none; }
    ModRequest begin(ModAction action,ModId mod,ModProgress phase) noexcept {
        if(next_==std::numeric_limits<uint64_t>::max()) return ModRequest::rejected;
        pending_={++next_,action,mod,phase};
        bool accepted=false;
        if(action==ModAction::scanDropped) accepted=target_.scanDroppedAtSafePoint(next_);
        else if(action==ModAction::importFromFiles) accepted=target_.chooseFiles(next_);
        else if(action==ModAction::importDiscovered) accepted=target_.importDiscovered(next_,mod);
        else if(action==ModAction::convertOnce) accepted=target_.convert(next_,mod);
        else accepted=target_.changeOverlay(next_,mod,action);
        if(!accepted) { pending_={}; return ModRequest::rejected; }
        return ModRequest::accepted;
    }
public:
    TitleModActions(NativeModTarget& target,TitlePageGate& gate) noexcept : target_(target),gate_(gate) {}
    bool openVerifiedTitlePage(uint64_t fresh) noexcept { return gate_.open(fresh,TitlePageKind::mods); }
    void closeTitlePage(uint64_t page) noexcept { gate_.close(page,TitlePageKind::mods); }
    void invalidatePage() noexcept { gate_.invalidate(); }
    ModLastResult lastResult() const noexcept { return last_; }
    ModOperation operation() const noexcept { return pending_; }
    ModInfo catalogStatus(ModId mod) const noexcept { return target_.inspect(mod); }
    // Called only by the serialized host's bounded automatic-discovery policy,
    // on launch/resume/safe resource reload, not once per game tick. This is
    // independent of the actual guest settings page because the user requested
    // automatic use of validated compatible drops. The backend owns validation,
    // conversion, opt-out preference and pending/actual snapshot state.
    ModRequest scanAtSafePoint() noexcept {
        return idle() ? begin(ModAction::scanDropped,0,ModProgress::discoveringDropped) : ModRequest::busy;
    }

    ModRequest activate(uint64_t page,ModAction action,ModId mod=0) noexcept {
        if(!gate_.active(page,TitlePageKind::mods)) return ModRequest::inactive;
        if(!idle()) return ModRequest::busy;
        if(action==ModAction::scanDropped) return ModRequest::unavailable;
        if(action==ModAction::importFromFiles)
            return mod==0 ? begin(action,0,ModProgress::choosingFile) : ModRequest::unavailable;
        if(!mod) return ModRequest::unavailable;
        if(action==ModAction::importDiscovered) return begin(action,mod,ModProgress::importing);
        const ModInfo info=target_.inspect(mod);
        if(info.compatibility==ModCompatibility::missing &&
           (action!=ModAction::disable || (!info.enabled && !info.pendingOverlayChange)))
            return ModRequest::unavailable; // known missing/queued sources may still be opted out
        if(info.pendingOverlayChange && action!=ModAction::disable) return ModRequest::busy;
        if(info.compatibility==ModCompatibility::incompatible && action!=ModAction::disable)
            return ModRequest::unavailable;
        switch(action) {
            case ModAction::convertOnce:
                if(info.enabled) return ModRequest::unavailable;
                if(info.compatibility==ModCompatibility::ready) return ModRequest::unchanged;
                if(info.compatibility!=ModCompatibility::needsConversion) return ModRequest::unavailable;
                return begin(action,mod,ModProgress::converting);
            case ModAction::enable:
                if(info.compatibility!=ModCompatibility::ready) return ModRequest::unavailable;
                if(info.enabled && info.preference!=ModPreference::userDisabled) return ModRequest::unchanged;
                break;
            case ModAction::disable:
                if(!info.enabled && info.preference==ModPreference::userDisabled && !info.pendingOverlayChange) return ModRequest::unchanged;
                break;
            case ModAction::moveEarlier:
            case ModAction::moveLater:
                if(info.compatibility!=ModCompatibility::ready) return ModRequest::unavailable;
                break;
            default: return ModRequest::unavailable;
        }
        return begin(action,mod,ModProgress::applyingAtSafePoint);
    }
    // Explicit Files choice accepted by picker. Import continues if the app
    // resigns active or menu closes while Files is visible; no automatic enable.
    bool didSelectFiles(uint64_t op) noexcept {
        if(op!=pending_.token || pending_.progress!=ModProgress::choosingFile) return false;
        pending_.progress=ModProgress::importing; return true;
    }
    // Importer has staged/inspected a bare pack; do not commit until native
    // page confirmation. User may reopen the page after Files dismissal.
    bool requireTargetConfirmation(uint64_t op) noexcept {
        if(op!=pending_.token || pending_.progress!=ModProgress::importing) return false;
        pending_.progress=ModProgress::confirmingTarget; return true;
    }
    bool confirmTarget(uint64_t page,uint64_t op,bool accept) noexcept {
        if(!gate_.active(page,TitlePageKind::mods) || op!=pending_.token ||
            pending_.progress!=ModProgress::confirmingTarget) return false;
        if(!target_.confirmImportTarget(op,accept)) return false;
        pending_.progress=accept ? ModProgress::importing : ModProgress::cancelling;
        return true;
    }
    // Only backend completion of this specific accepted operation is consumed.
    // Stale callbacks cannot affect a newer import/conversion or activate mods.
    bool complete(uint64_t op,ModCompletion result) noexcept {
        if(idle() || op!=pending_.token || result==ModCompletion::none) return false;
        bool allowed=result==ModCompletion::failed || result==ModCompletion::cancelled;
        switch(pending_.progress) {
            case ModProgress::discoveringDropped:
                allowed |= result==ModCompletion::scanned || result==ModCompletion::queuedForReload;
                break;
            case ModProgress::importing:
                allowed |= result==ModCompletion::imported || result==ModCompletion::requiresExplicitConversion;
                break;
            case ModProgress::converting: allowed |= result==ModCompletion::converted; break;
            case ModProgress::applyingAtSafePoint:
                allowed |= result==ModCompletion::applied || result==ModCompletion::queuedForReload;
                break;
            default: break;
        }
        if(!allowed) return false;
        last_={pending_.token,pending_.action,pending_.mod,result};
        pending_={}; return true;
    }
};
}

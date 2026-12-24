#pragma once
#include "CSIOSModCatalog.h"
#include "CSModOverlay.hpp"
#include "CSTitleModActions.hpp"
#include <memory>
#include <string>
#include <vector>

namespace cs_ios_mod_catalog {
struct Row {
    csios::ModId id=0;
    std::string sourceID,name,installedID;
    csios::ModInfo info;
    bool canMoveEarlier=false,canMoveLater=false;
};
struct Snapshot {
    uint64_t generation=0;
    std::vector<Row> lowToHigh;
    bool lastScanComplete=false;
};
// One app-private preference file for the verified title. Failure prevents
// auto-use but must not block booting the unmodified title.
bool initialize(const std::string& privatePreferenceFile,const std::string& privatePackRoot,
                const colorsplash::ModTarget& exactTitle) noexcept;
// Called before *any* guest/resource work starts. No publication after this
// boundary until a genuinely cache-invalidating reload path is proven.
void markGuestStarted() noexcept;
std::shared_ptr<const Snapshot> snapshot() noexcept;
csios::ModInfo inspect(csios::ModId id) noexcept;
// Persist explicit preference changes. Return true only when committed, with
// publication queued for next cold launch under current conservative policy.
bool change(csios::ModId id,csios::ModAction action) noexcept;
}

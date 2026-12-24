#pragma once
#include "CSTitleModActions.hpp"
#include "CSNativeSettingsDialog.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace csios {
// App-owner publishes an immutable, validated catalog in load/precedence order.
// IDs are opaque, unique and never host paths. This does not scan/install on the
// guest UI callback; the real scanner publishes changes on its utility owner.
struct NativeModCatalogRow {
    ModId id=0;
    std::string name;
    bool discovered=false;
    bool canMoveEarlier=false;
    bool canMoveLater=false;
};
struct NativeModCatalogSnapshot {
    uint64_t revision=0;
    std::vector<NativeModCatalogRow> rows;
};
class NativeModCatalogTarget {
public:
    virtual ~NativeModCatalogTarget()=default;
    // Return the same retained immutable snapshot while unchanged, promptly
    // and thread-safely. Never read Files, convert assets or block the guest.
    virtual std::shared_ptr<const NativeModCatalogSnapshot> snapshotCatalog() const noexcept=0;
    // Optional bridge drains bounded deferred worker completions onto this same
    // serialized dialog owner, immediately before query/action (never reenter
    // TitleModActions synchronously during an accepted backend call).
    virtual void drainCompletions() noexcept {}
    // Do not enable unsupported explicit actions merely because a catalog is live.
    virtual bool canImportFiles() const noexcept { return true; }
    virtual bool canImportDiscovered(ModId) const noexcept { return true; }
    virtual bool canConvert(ModId) const noexcept { return true; }
};

// One guest-dialog owner; the authoritative TitleModActions instance must be
// the same one receiving asynchronous backend completions and automatic scans.
class NativeModsPageController final {
    enum class View : uint8_t { catalog,manage };
    enum class Choice : uint8_t { none,importFiles,manage,refresh,previous,next,importDrop,convert,enable,disable,earlier,later,confirmYes,confirmNo,back };
    TitleModActions& actions_;
    NativeModCatalogTarget& catalog_;
    uint64_t page_=0;
    ModId selected_=0;
    View view_=View::catalog;
    std::shared_ptr<const NativeModCatalogSnapshot> checked_;
    struct Rendered {
        uint64_t page=0,operationToken=0;
        ModProgress progress=ModProgress::idle;
        ModId row=0;
        View view=View::catalog;
        std::shared_ptr<const NativeModCatalogSnapshot> catalog;
        std::array<Choice,CS_DIALOG_SLOTS> choices{};
    } rendered_;
    std::shared_ptr<const NativeModCatalogSnapshot> currentCatalog();
    const NativeModCatalogRow* selected(const std::shared_ptr<const NativeModCatalogSnapshot>&);
    bool active(uint64_t)const noexcept;
    unsigned request(Choice,ModId,uint64_t);
public:
    NativeModsPageController(TitleModActions& actions,NativeModCatalogTarget& catalog) noexcept : actions_(actions),catalog_(catalog) {}
    bool open(uint64_t token);
    bool presentation(uint64_t token,CSDialogPresentation& out);
    unsigned activate(uint64_t token,unsigned slot);
    void close(uint64_t token) noexcept;
};

// Call once from the concrete app owner before guest Settings dialog use.
// Both referenced objects must live for the process, with callbacks serialized
// by the real guest/native owner. No backend = no page registration.
bool registerNativeModsPage(TitleModActions&,NativeModCatalogTarget&) noexcept;
}

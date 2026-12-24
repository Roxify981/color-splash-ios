#ifndef CS_IOS_CONTENT_MODS_HPP
#define CS_IOS_CONTENT_MODS_HPP
#include "CSModOverlay.hpp"
#include <memory>
#include <string>
#include <vector>

// Original iOS read-only content mount adapter. Kept separate from upstream
// packs::init/codepatch/shader routes. The installed store is app-private and
// initialized exactly once for the actual verified built-in title.
namespace cs_ios_content_mods {
bool initialize(const std::string& installedPacksRoot,const colorsplash::ModTarget& exactTitle,std::string& error);
std::shared_ptr<colorsplash::ModOverlay> store();
std::string file(const std::string& normalizedContentRelativePath);
std::string directory(const std::string& normalizedContentRelativePath);
std::vector<colorsplash::ModEntry> entries(const std::string& normalizedContentRelativeDir);
std::string activeSaveStateKey();
// Guest write routes may use only actual private save/MLC storage. No writes to
// signed baseline or immutable active mod pack, including from loaded states.
bool writableGuestPath(const std::string& normalizedGuestPath);
}
#endif

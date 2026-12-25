#pragma once
#include <cstdint>
// Actual game-menu signal is not a Settings authorization token. It only
// gives native GamePad touch priority over optional host virtual controls.
namespace csios {
constexpr bool nativeMenuOwnsTouch(bool nativeDialog, std::uint32_t state,
                                   std::uint32_t offTv, std::uint32_t menu) noexcept {
    return nativeDialog || ((state & offTv) != 0 && (state & menu) != 0);
}
}

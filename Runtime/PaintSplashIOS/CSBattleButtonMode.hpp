#pragma once
#include <cstdint>

namespace csios {
// one_picture's public control setting uses type 0 (touch) and 1 (buttons).
// Marker 1 denotes a temporary supplied control setting stripped from cf.bin
// by the existing upstream for_file(); marker 2 retains the player's choice.
// Never alter an unknown mode, unknown marker, or saved/copied configuration.
class BattleButtonMode {
public:
    struct Edit {
        bool change = false;
        uint8_t marker = 0;
        uint32_t type = 0;
    };
    void reset() noexcept { owner_ = 0; }

    // Called BEFORE upstream give_buttons so temporary mode 1 is not
    // interpreted as a player's choice when the relevant battle ends.
    Edit before(uint32_t owner, uint8_t marker, uint32_t type,
                bool eligible) noexcept {
        if (owner_ && (owner_ != owner || marker != 1 || type != 1))
            reset(); // new owner or native change; never overwrite it
        if (!owner_ || eligible) return {};
        reset();
        return {true, 2, 0};
    }

    // Called AFTER upstream give_buttons. It already handles normal/default
    // marker 0. Only the known touch-mode "chosen" case needs an iOS fallback:
    // hardware prompts are active but the native game still ignores buttons.
    Edit after(uint32_t owner, uint8_t marker, uint32_t type,
               bool eligible) noexcept {
        if (!owner || !eligible || marker != 2 || type != 0 || owner_)
            return {};
        owner_ = owner;
        return {true, 1, 1};
    }

private:
    uint32_t owner_ = 0;
};
}

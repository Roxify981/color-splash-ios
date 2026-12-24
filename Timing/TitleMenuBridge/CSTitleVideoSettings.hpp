#pragma once

#include "../PaintSplashAdaptation/CSOriginalCadencePolicy.hpp"
#include "CSTitlePageGate.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace csios {

enum class TitleVideoRow : uint8_t { fps, gamePadResolution };
enum class TitleMenuResult : uint8_t { applied, unchanged, invalid, inactive, saveFailed };

struct TitleVideoPreferences {
    unsigned fps = 30;
    unsigned gamePadPercent = 100;
};
struct TitleVideoConfiguration {
    TitleVideoPreferences stored;
    PresentationPolicy presentation;
};

constexpr std::array<unsigned,3> titleFPSOptions{30,60,120};
constexpr std::array<unsigned,7> titleGamePadScales{0,100,125,150,200,250,300};
inline bool validFPS(unsigned n) {
    return std::find(titleFPSOptions.begin(),titleFPSOptions.end(),n) != titleFPSOptions.end();
}
inline bool validScale(unsigned n) {
    return std::find(titleGamePadScales.begin(),titleGamePadScales.end(),n) != titleGamePadScales.end();
}

class TitleVideoTarget {
public:
    virtual ~TitleVideoTarget() = default;
    // Implementation must save this complete record atomically. No user save
    // data/layout archive is involved: this is app-owned preference data.
    virtual bool store(TitleVideoPreferences) noexcept = 0;
    // Queues renderer config for next frame and a display hint on the iOS
    // main thread, with no guest tick, game clock, TV setting or audio changes.
    virtual void queue(TitleVideoConfiguration) noexcept = 0;
};

// Internal backend. Instantiate only after title engine and renderer are ready.
// Does not construct menu widgets. A verified guest title-menu action callback
// must open/close the unique page context and call activate with that context.
class TitleVideoSettings final {
    TitleVideoTarget& target_;
    TitleVideoPreferences prefs_;
    unsigned screenHz_;
    TitlePageGate& gate_;
public:
    TitleVideoSettings(TitleVideoTarget& target, TitleVideoPreferences initial, unsigned screenHz, TitlePageGate& gate) noexcept
        : target_(target), prefs_(initial), screenHz_(screenHz ? screenHz : 60u), gate_(gate) {
        if (!validFPS(prefs_.fps)) prefs_.fps = 30;
        if (!validScale(prefs_.gamePadPercent)) prefs_.gamePadPercent = 100;
    }
    TitleVideoPreferences current() const noexcept { return prefs_; }
    TitleVideoConfiguration configuration() const noexcept {
        return {prefs_,plan(prefs_.fps,screenHz_)};
    }
    void restoreAtBoot() noexcept { target_.queue(configuration()); }
    // Caller receives fresh, nonzero IDs from the actual title page lifecycle.
    // This guards stale menu events; it is not proof that the title hook exists.
    bool openVerifiedTitlePage(uint64_t id) noexcept {
        return gate_.open(id,TitlePageKind::video);
    }
    void closeTitlePage(uint64_t id) noexcept { gate_.close(id,TitlePageKind::video); }
    void invalidatePage() noexcept { gate_.invalidate(); }
    void displayChanged(unsigned maxHz) noexcept {
        screenHz_ = maxHz ? maxHz : 60u;
        target_.queue(configuration());
    }
    TitleMenuResult activate(uint64_t id, TitleVideoRow row, unsigned selectedIndex) noexcept {
        if (!gate_.active(id,TitlePageKind::video)) return TitleMenuResult::inactive;
        TitleVideoPreferences next = prefs_;
        switch(row) {
            case TitleVideoRow::fps:
                if (selectedIndex >= titleFPSOptions.size()) return TitleMenuResult::invalid;
                next.fps = titleFPSOptions[selectedIndex]; break;
            case TitleVideoRow::gamePadResolution:
                if (selectedIndex >= titleGamePadScales.size()) return TitleMenuResult::invalid;
                next.gamePadPercent = titleGamePadScales[selectedIndex]; break;
            default: return TitleMenuResult::invalid;
        }
        if (next.fps == prefs_.fps && next.gamePadPercent == prefs_.gamePadPercent)
            return TitleMenuResult::unchanged;
        if (!target_.store(next)) return TitleMenuResult::saveFailed;
        prefs_ = next;
        target_.queue(configuration());
        return TitleMenuResult::applied;
    }
};
} // namespace csios

#ifndef COLOR_SPLASH_HOST_HPP
#define COLOR_SPLASH_HOST_HPP

#include <cmath>
#include <cstdint>

// Portable lifecycle for a statically linked engine. Call only on one serial
// executor. The engine must outlive Host and must not re-enter it in a callback.
namespace colorsplash {

enum class PauseReason : std::uint8_t { inactive = 1, settings = 2, interrupted = 4 };
enum class Phase { cold, running, paused, failed, closed };
enum class Failure { none, no_engine, no_gamepad_mode, boot_failed, invalid_tick_rate, tick_failed, render_failed };
enum class Frame { presented, no_drawable, failed };

struct Engine {
    virtual ~Engine() = default;
    // Must force the title's genuine off-TV gameplay state, not just drop a TV
    // framebuffer. Ordinary dual-screen inventory may not contain gameplay.
    virtual bool selectGamePadOnlyBoot() noexcept = 0;
    virtual bool bootLinkedTitle() noexcept = 0;
    virtual unsigned nativeTicksPerSecond() const noexcept = 0;
    virtual void clearInput() noexcept = 0;
    virtual void setSuspended(bool) noexcept = 0;
    virtual bool tick() noexcept = 0; // Exactly one authoritative game update.
    virtual Frame renderGamePad(double alpha) noexcept = 0; // Never advances simulation.
    // Must be valid after partially initialized mode/setup/boot calls.
    virtual void shutDown() noexcept = 0;
};

class Host final {
    Engine *core_;
    Phase state_ = Phase::cold;
    Failure error_ = Failure::none;
    unsigned hz_ = 0;
    unsigned pauses_ = 0;
    bool ownsSession_ = false;
    bool activeSession() const noexcept { return state_ == Phase::running || state_ == Phase::paused; }
    void release() noexcept {
        if (ownsSession_) { ownsSession_ = false; core_->shutDown(); }
    }
    bool fail(Failure why) noexcept {
        state_ = Phase::failed; error_ = why; release(); return false;
    }
public:
    explicit Host(Engine *engine) noexcept : core_(engine) {}
    Host(const Host &) = delete;
    Host &operator=(const Host &) = delete;
    ~Host() { stop(); }
    Phase phase() const noexcept { return state_; }
    Failure failure() const noexcept { return error_; }
    unsigned nativeTicksPerSecond() const noexcept { return activeSession() ? hz_ : 0; }
    // Call immediately when the root game view/surface is ready; no Start UI.
    bool boot() noexcept {
        if (activeSession()) return true;
        if (state_ != Phase::cold) return false;
        if (!core_) return fail(Failure::no_engine);
        ownsSession_ = true;
        if (!core_->selectGamePadOnlyBoot()) return fail(Failure::no_gamepad_mode);
        if (!core_->bootLinkedTitle()) return fail(Failure::boot_failed);
        hz_ = core_->nativeTicksPerSecond(); // Supplied by the title, not screen Hz.
        if (hz_ != 30 && hz_ != 60) return fail(Failure::invalid_tick_rate);
        state_ = pauses_ ? Phase::paused : Phase::running;
        if (pauses_) { core_->clearInput(); core_->setSuspended(true); }
        return true;
    }
    void setPaused(PauseReason reason, bool on) noexcept {
        const unsigned bit = static_cast<unsigned>(reason);
        if (bit != 1 && bit != 2 && bit != 4) return;
        if (state_ == Phase::failed || state_ == Phase::closed) return;
        pauses_ = on ? pauses_ | bit : pauses_ & ~bit;
        if (state_ == Phase::running && pauses_) {
            state_ = Phase::paused; core_->clearInput(); core_->setSuspended(true);
        } else if (state_ == Phase::paused && !pauses_) {
            core_->clearInput(); core_->setSuspended(false); state_ = Phase::running;
        }
    }
    bool tick() noexcept {
        if (state_ != Phase::running) return false;
        return core_->tick() || fail(Failure::tick_failed);
    }
    // Feed interpolation phase from the fixed-step scheduler. No drawable means
    // the OS surface is temporarily unavailable; it is not a fatal core error.
    Frame render(double alpha) noexcept {
        if (state_ == Phase::failed) return Frame::failed;
        if (state_ != Phase::running || !std::isfinite(alpha) || alpha < 0.0 || alpha > 1.0) return Frame::no_drawable;
        const Frame result = core_->renderGamePad(alpha);
        if (result == Frame::failed) fail(Failure::render_failed);
        return result;
    }
    void stop() noexcept {
        if (state_ != Phase::failed) state_ = Phase::closed;
        release();
    }
};
} // namespace colorsplash
#endif

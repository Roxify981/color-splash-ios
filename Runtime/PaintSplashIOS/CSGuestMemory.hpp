// Original guarded virtual-memory reservation for statically linked guest data.
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <sys/mman.h>
#include <unistd.h>

namespace colorsplash {
class GuestMemoryWindow final {
    std::uint8_t* reservation_ = nullptr;
    std::size_t total_ = 0, guard_ = 0, guest_ = 0;
public:
    GuestMemoryWindow() = default;
    GuestMemoryWindow(const GuestMemoryWindow&) = delete;
    GuestMemoryWindow& operator=(const GuestMemoryWindow&) = delete;
    ~GuestMemoryWindow() { if (reservation_) ::munmap(reservation_, total_); }
    // OS chooses one non-overwriting address range. Prefix, first guest pages
    // (null), and suffix stay PROT_NONE; only ordinary guest data is R/W.
    // A failed 64-bit address-space reservation is a real boot failure, never
    // justified by disabling protections or requesting executable memory.
    bool reserve(std::size_t guestBytes, std::size_t guardBytes) noexcept {
        if (reservation_) return false;
        const long rawPage = ::sysconf(_SC_PAGESIZE);
        if (rawPage <= 0) return false;
        const auto page = static_cast<std::size_t>(rawPage);
        if (!guardBytes || guestBytes <= guardBytes || guestBytes % page || guardBytes % page || guardBytes > (std::numeric_limits<std::size_t>::max()-guestBytes)/2) return false;
        const auto total = guestBytes + 2 * guardBytes;
        auto* p = ::mmap(nullptr,total,PROT_NONE,MAP_PRIVATE|MAP_ANON,-1,0);
        if(p==MAP_FAILED) return false;
        auto* raw=static_cast<std::uint8_t*>(p);
        if (::mprotect(raw+2*guardBytes,guestBytes-guardBytes,PROT_READ|PROT_WRITE)!=0) { ::munmap(raw,total);return false; }
        reservation_=raw; total_=total; guard_=guardBytes; guest_=guestBytes;
        return true;
    }
    std::uint8_t* base() const noexcept { return reservation_ ? reservation_+guard_ : nullptr; }
    std::size_t guestBytes() const noexcept { return guest_; }
    std::size_t guardBytes() const noexcept { return guard_; }
};
}

// Validate the signed bundle's fixed external-pack location before native boot.
// Empty directory entries are not required to survive IPA signing/extraction.
#pragma once
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace colorsplash {
enum class FrozenPatchDirectoryState { Empty, Missing, Invalid };

namespace frozen_patch_detail {
struct ScopedDescriptor final {
    int fd;
    explicit ScopedDescriptor(int value) noexcept : fd(value) {}
    ScopedDescriptor(const ScopedDescriptor&) = delete;
    ScopedDescriptor& operator=(const ScopedDescriptor&) = delete;
    ~ScopedDescriptor() { if (fd >= 0) ::close(fd); }
    int release() noexcept { const int value = fd; fd = -1; return value; }
};
inline bool sameDirectory(const struct stat& a, const struct stat& b) noexcept {
    return S_ISDIR(a.st_mode) && S_ISDIR(b.st_mode) && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
}

// Accept only a verified existing, readable, empty directory or true absence
// of the exact child of an existing bundle directory. All other failures are
// invalid. In particular lstat-like lookup does not turn a broken symlink into
// an apparent absence. Never create or fall back to a writable patch location.
inline FrozenPatchDirectoryState inspectFrozenPatchDirectory(const std::string& bundleRoot) noexcept {
    using State = FrozenPatchDirectoryState;
    using namespace frozen_patch_detail;
    try {
        if (bundleRoot.empty() || bundleRoot.front() != '/' || bundleRoot.find('\0') != std::string::npos) return State::Invalid;
        std::string rootPath = bundleRoot;
        while (rootPath.size() > 1 && rootPath.back() == '/') rootPath.pop_back();
        if (rootPath == "/") return State::Invalid;
        ScopedDescriptor root(::open(rootPath.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (root.fd < 0) return State::Invalid;
        constexpr char child[] = "FixedPatches";
        struct stat before{};
        if (::fstatat(root.fd, child, &before, AT_SYMLINK_NOFOLLOW) != 0) {
            // ENOENT now refers to one direct child, not a missing parent.
            return errno == ENOENT ? State::Missing : State::Invalid;
        }
        if (!S_ISDIR(before.st_mode)) return State::Invalid;
        ScopedDescriptor folder(::openat(root.fd, child, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (folder.fd < 0) return State::Invalid;
        struct stat opened{};
        if (::fstat(folder.fd, &opened) != 0 || !sameDirectory(before, opened)) return State::Invalid;
        DIR* stream = ::fdopendir(folder.fd);
        if (!stream) return State::Invalid;
        (void)folder.release(); // fdopendir/closedir now own this descriptor.
        bool empty = true;
        for (;;) {
            errno = 0;
            const dirent* entry = ::readdir(stream);
            if (!entry) { if (errno != 0) empty = false; break; }
            if (std::strcmp(entry->d_name, ".") != 0 && std::strcmp(entry->d_name, "..") != 0) {
                empty = false;
                break;
            }
        }
        struct stat after{};
        const bool same = ::fstatat(root.fd, child, &after, AT_SYMLINK_NOFOLLOW) == 0 && sameDirectory(opened, after);
        const bool closed = ::closedir(stream) == 0;
        return empty && same && closed ? State::Empty : State::Invalid;
    } catch (...) {
        return State::Invalid;
    }
}
}

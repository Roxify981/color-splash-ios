#ifndef CS_ASSET_READ_AHEAD_HPP
#define CS_ASSET_READ_AHEAD_HPP
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <limits>
#include <list>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Portable, original support layer for immutable resources already inside the
// application package. Not an importer, decompressor, or replacement for a
// game's filesystem. All identifiers are relative to the fixed asset root.
namespace colorsplash {
namespace fs = std::filesystem;
class AssetReadAhead final {
public:
    using Blob = std::vector<std::uint8_t>;
    using Data = std::shared_ptr<const Blob>;
    enum class Status { ready, not_cached, invalid_relative_path, missing, io_error, too_large };
    struct Result { Status status; Data bytes; };
    struct Limits {
        std::size_t residentBytes = 32u * 1024u * 1024u;
        std::size_t maxFileBytes = 4u * 1024u * 1024u;
        std::size_t residentEntries = 128;
        std::size_t outstandingHints = 16;
    };
    struct Stats {
        std::uint64_t hits = 0, misses = 0, completedHints = 0, fileReads = 0;
        std::uint64_t fileBytes = 0, ioNanoseconds = 0, evictions = 0;
        std::size_t cachedBytes = 0, cachedEntries = 0, pendingHints = 0;
    };
private:
    struct Entry { Data bytes; std::list<std::string>::iterator lru; };
    struct Work { std::string key; std::uint64_t generation; };
    fs::path root_;
    Limits limits_;
    mutable std::mutex mutex_;
    std::condition_variable ready_, idle_;
    std::deque<Work> queue_;
    std::unordered_set<std::string> pending_;
    std::list<std::string> lru_;
    std::unordered_map<std::string, Entry> cache_;
    Stats stats_{};
    std::uint64_t generation_ = 0;
    bool stopping_ = false, active_ = false;
    std::thread worker_;

    // Treat backslashes and drive/stream syntax consistently on every host.
    static bool relativeKey(const std::string &s) {
        if (s.empty() || s.size() > 4096 || s.front() == '/' || s.back() == '/' ||
            s.find('\\') != std::string::npos || s.find(':') != std::string::npos ||
            s.find('\0') != std::string::npos) return false;
        for (std::size_t start = 0; start <= s.size();) {
            auto end = s.find('/', start);
            if (end == std::string::npos) end = s.size();
            const auto len = end - start;
            if (len == 0 || (len == 1 && s[start] == '.') ||
                (len == 2 && s[start] == '.' && s[start+1] == '.')) return false;
            if (end == s.size()) return true;
            start = end + 1;
        }
        return false;
    }
    bool underRoot(const fs::path &file) const {
        auto r = root_.begin(), f = file.begin();
        for (; r != root_.end(); ++r, ++f) if (f == file.end() || *f != *r) return false;
        return f != file.end();
    }
    Result readFile(const std::string &key) const {
        if (!relativeKey(key)) return {Status::invalid_relative_path, {}};
        try {
            std::error_code ec;
            const auto file = fs::canonical(root_ / fs::path(key), ec);
            if (ec) return {ec == std::errc::no_such_file_or_directory ? Status::missing : Status::io_error, {}};
            if (!underRoot(file)) return {Status::invalid_relative_path, {}};
            if (!fs::is_regular_file(file, ec) || ec) return {Status::io_error, {}};
            auto length = fs::file_size(file, ec);
            if (ec) return {Status::io_error, {}};
            if (length > limits_.maxFileBytes || length > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) return {Status::too_large, {}};
            auto bytes = std::make_shared<Blob>(static_cast<std::size_t>(length));
            std::ifstream in(file, std::ios::binary);
            if (!in) return {Status::io_error, {}};
            if (length && !in.read(reinterpret_cast<char *>(bytes->data()), static_cast<std::streamsize>(length))) return {Status::io_error, {}};
            return {Status::ready, std::move(bytes)};
        } catch (const std::exception &) { return {Status::io_error, {}}; }
    }
    void touch(typename std::unordered_map<std::string, Entry>::iterator i) {
        lru_.splice(lru_.begin(), lru_, i->second.lru);
    }
    void removeLast() {
        auto i = cache_.find(lru_.back());
        stats_.cachedBytes -= i->second.bytes->size();
        cache_.erase(i); lru_.pop_back(); ++stats_.evictions;
    }
    void remember(const std::string &key, Data data) {
        if (!data || !limits_.residentEntries || data->size() > limits_.residentBytes) return;
        auto existing = cache_.find(key);
        if (existing != cache_.end()) { touch(existing); return; }
        while (!lru_.empty() && (cache_.size() >= limits_.residentEntries || data->size() > limits_.residentBytes - stats_.cachedBytes)) removeLast();
        lru_.push_front(key);
        try { cache_.emplace(key, Entry{data, lru_.begin()}); }
        catch (...) { lru_.pop_front(); throw; }
        stats_.cachedBytes += data->size();
    }
    void record(const Result &r, std::chrono::steady_clock::duration elapsed) {
        if (r.status == Status::ready) { ++stats_.fileReads; stats_.fileBytes += r.bytes->size(); }
        stats_.ioNanoseconds += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
    }
    void worker() {
        std::unique_lock<std::mutex> lk(mutex_);
        for (;;) {
            ready_.wait(lk, [&] { return stopping_ || !queue_.empty(); });
            if (stopping_) break;
            auto w = std::move(queue_.front()); queue_.pop_front(); active_ = true;
            lk.unlock();
            auto start = std::chrono::steady_clock::now(); auto r = readFile(w.key); auto elapsed = std::chrono::steady_clock::now() - start;
            lk.lock();
            record(r, elapsed);
            if (w.generation == generation_) {
                pending_.erase(w.key); ++stats_.completedHints;
                if (!stopping_ && r.status == Status::ready) {
                    try { remember(w.key, std::move(r.bytes)); } catch (...) { /* hint is best effort */ }
                }
            }
            active_ = false;
            if (queue_.empty()) idle_.notify_all();
        }
        idle_.notify_all();
    }
public:
    explicit AssetReadAhead(fs::path root, Limits limits) : root_(fs::canonical(root)), limits_(limits) {
        if (!fs::is_directory(root_) || root_ == root_.root_path()) throw std::invalid_argument("asset root must be a dedicated directory");
        // No worker starts before the fixed root and limits have been validated.
        worker_ = std::thread([this] { worker(); });
    }
    explicit AssetReadAhead(fs::path root) : AssetReadAhead(std::move(root), Limits{}) {}
    AssetReadAhead(const AssetReadAhead &) = delete;
    AssetReadAhead &operator=(const AssetReadAhead &) = delete;
    ~AssetReadAhead() {
        { std::lock_guard<std::mutex> lk(mutex_); stopping_ = true; queue_.clear(); }
        ready_.notify_all(); worker_.join();
    }
    // Hint only. No disk access on caller thread. Duplicate and excess hints are
    // discarded. Do not flood this from the presentation callback.
    bool prefetch(const std::string &key) {
        if (!relativeKey(key)) return false;
        std::lock_guard<std::mutex> lk(mutex_);
        if (stopping_ || pending_.size() >= limits_.outstandingHints || pending_.count(key) || cache_.count(key)) return false;
        pending_.insert(key);
        try { queue_.push_back({key, generation_}); } catch (...) { pending_.erase(key); throw; }
        ready_.notify_one(); return true;
    }
    // No filesystem I/O. Shared handles remain valid after eviction or trimming.
    Result tryGet(const std::string &key) {
        if (!relativeKey(key)) return {Status::invalid_relative_path, {}};
        std::lock_guard<std::mutex> lk(mutex_);
        auto i = cache_.find(key);
        if (i == cache_.end()) { ++stats_.misses; return {Status::not_cached, {}}; }
        ++stats_.hits; touch(i); return {Status::ready, i->second.bytes};
    }
    // Synchronous demand-read fallback, only on the title's existing loading
    // path. Never wait on speculative work. Files beyond limit use its native
    // validated streaming path instead; this helper will not allocate them.
    Result readNow(const std::string &key) {
        std::uint64_t gen;
        if (!relativeKey(key)) return {Status::invalid_relative_path, {}};
        {
            std::lock_guard<std::mutex> lk(mutex_); auto i = cache_.find(key);
            if (i != cache_.end()) { ++stats_.hits; touch(i); return {Status::ready, i->second.bytes}; }
            ++stats_.misses; gen = generation_;
        }
        auto start = std::chrono::steady_clock::now(); auto r = readFile(key); auto elapsed = std::chrono::steady_clock::now() - start;
        std::lock_guard<std::mutex> lk(mutex_); record(r, elapsed);
        if (gen == generation_ && r.status == Status::ready) {
            try { remember(key, r.bytes); } catch (...) { /* demand data still valid */ }
        }
        return r;
    }
    // Call on memory warning/background. Outstanding read may finish but stale
    // work will not repopulate the cache. Consumers must release retained blobs.
    void clear() {
        std::lock_guard<std::mutex> lk(mutex_); ++generation_; pending_.clear(); queue_.clear(); cache_.clear(); lru_.clear(); stats_.cachedBytes = 0;
        if (!active_) idle_.notify_all();
    }
    Stats stats() const {
        std::lock_guard<std::mutex> lk(mutex_); auto s = stats_; s.cachedEntries = cache_.size(); s.pendingHints = pending_.size(); return s;
    }
    // For diagnostics and unit tests only. Never block UI or tick on this.
    bool waitForHints(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(mutex_); return idle_.wait_for(lk, timeout, [&] { return queue_.empty() && !active_; });
    }
};
} // namespace colorsplash
#endif

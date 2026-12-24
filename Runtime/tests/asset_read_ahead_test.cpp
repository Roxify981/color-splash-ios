#include "CSAssetReadAhead.hpp"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iostream>
using Cache = colorsplash::AssetReadAhead;
namespace fs = std::filesystem;
using namespace std::chrono_literals;
static void put(const fs::path &p, const std::string &s) { std::ofstream(p, std::ios::binary) << s; }
static std::string text(const Cache::Result &r) { assert(r.status == Cache::Status::ready && r.bytes); return {r.bytes->begin(), r.bytes->end()}; }
int main() {
    char dir[] = "/tmp/cs_asset_test_XXXXXX";
    assert(::mkdtemp(dir));
    const fs::path base(dir), root(base / "bundle"); fs::create_directory(root); fs::create_directory(root/"nested");
    put(root/"a","aaaa"); put(root/"b","bbbb"); put(root/"c","cccc"); put(root/"empty","");
    put(root/"large","0123456789"); put(root/"nested/d","d"); put(base/"outside","private fixture");
    fs::create_symlink(base/"outside",root/"escape");
    {
        Cache c(root, {8, 8, 2, 4});
        assert(c.prefetch("a")); assert(c.waitForHints(2s)); assert(text(c.tryGet("a")) == "aaaa");
        assert(!c.prefetch("a") && c.stats().fileReads == 1);
        auto demand = c.readNow("a"); assert(text(demand) == "aaaa" && c.stats().fileReads == 1);
        assert(text(c.readNow("b")) == "bbbb"); assert(text(c.readNow("a")) == "aaaa");
        assert(text(c.readNow("c")) == "cccc");
        assert(c.tryGet("b").status == Cache::Status::not_cached); // LRU eviction
        assert(text(c.tryGet("a")) == "aaaa" && c.stats().cachedEntries == 2 && c.stats().cachedBytes == 8 && c.stats().evictions == 1);
        for (auto p : {"../outside","/tmp/thing","C:x","nested//d","./a","nested/../a","nested\\d","a/"}) {
            assert(!c.prefetch(p)); assert(c.readNow(p).status == Cache::Status::invalid_relative_path);
        }
        assert(c.readNow("escape").status == Cache::Status::invalid_relative_path);
        assert(c.readNow("unknown").status == Cache::Status::missing);
        assert(c.readNow("large").status == Cache::Status::too_large);
        assert(text(c.readNow("empty")).empty());
        c.clear(); assert(c.stats().cachedEntries == 0 && c.stats().cachedBytes == 0 && c.tryGet("a").status == Cache::Status::not_cached);
        assert(text(demand) == "aaaa"); // external copies stay valid after trimming.
        assert(c.prefetch("nested/d")); c.clear(); assert(c.waitForHints(2s)); assert(c.tryGet("nested/d").status == Cache::Status::not_cached);
        assert(c.prefetch("nested/d")); assert(c.waitForHints(2s)); assert(text(c.tryGet("nested/d")) == "d");
    }
    { Cache disabled(root, {0,8,0,0}); assert(!disabled.prefetch("a")); assert(text(disabled.readNow("a")) == "aaaa"); assert(disabled.stats().cachedBytes == 0); }
    fs::remove_all(base);
    std::cout << "Asset read-ahead checks passed.\n";
}

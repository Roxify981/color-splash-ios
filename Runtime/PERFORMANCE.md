# Performance integration (original scaffold)

The supplied `include/CSAssetReadAhead.hpp` is a C++17 helper for **immutable, already-packaged** resources. It has asynchronous best-effort file hints, redundant-hint suppression, an LRU of verified-size byte blobs, read-only cached lookup, optional bounded demand reads and aggregate counters. It does not yet hook the game. It is not a ROM importer/parser, shader compiler, title-specific prediction algorithm or claims that the original title loads faster. No title data is included. Treat cache misses, unsupported paths and files above the limit as fallbacks, never substitute invented asset bytes.

## Build and launch

* The user's ZIP dump is input exclusively on the private build host for the final IPA. Preflight the archive with the packaging component; keep the exact original directory layout, executable revision, asset bytes, and save behavior. Preserve content inside the signed bundle (outside Xcode source Git history), not a second ZIP archive requiring extraction on the phone. No new user import or start menu in the final app. If an uncompiled preparatory helper is used, its import is a separate one-time staging step **before** compilation/signing of the final app. Keep AOT executable generation off stock iOS; shader pipelines are different and their cache can still populate as needed.
* Where upstream is used, the actual guest scheduler (`boot_runtime()` plus `start_game_thread()`) owns game execution. Do not add a second simulation clock. Request renderer-only frame interpolation; do not enable an upstream native-60 simulation change or modify guest swap timing solely to advertise 120 FPS. Scaling uses actual larger render targets where supported, not just final texture magnification. Independent quality and refresh settings may fall back gracefully for GPU/thermal headroom, leaving game TPS unchanged.
* For pipeline caches, convert and compile eligible shaders before packaging if the selected iOS API supports it. Warm known startup pipelines opportunistically from actual title runs using a cache keyed by exact executable, renderer build, iOS/GPU compatibility, and render settings. Keep device-specific mutable caches in the sandbox cache directory (not immutable resources or save files), allow eviction, and reject stale cache versions. Do not block startup on prewarming every scene, skip required draws, or synthesize missing content.

## Where the file helper belongs

The [Paint Splash filesystem implementation at c0ccf4b74c224f4e2957e64863a008fbdd6612cc](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/hle/fs.cpp) maps guest paths and applies case-insensitive matching and optional overlays before opening stdio handles. Preserve this mapping, exact reads/seeks/statuses, writable mounts, atomic saves, and guest thread synchronization. For a linked engine where real loading and whole-file readers are identified:

1. Create the helper for a dedicated packaged `content/` root only. Use the exact **resolved canonical relative filename**, not an unnormalized guest path. Do not use it for mutable/modded files, saves, or firmware. No external file requests are made. The bundle is assumed sealed/immutable, not an attacker-controlled live directory.
2. At actual room/scene transitions, send small hints for observed upcoming resource opens, not a recursive read of all game files. Each `prefetch(relativeName)` does no disk I/O on the caller and drops duplicates/full-queue hints. A single worker reads files in request order; if the platform needs lower thread priority, set a utility QoS in the iOS integration.
3. On loading paths known to need the complete file, `tryGet(relativeName)` is non-I/O; `readNow(relativeName)` falls back to synchronous read only there. Avoid calling `readNow` in render or UIKit callbacks. Native streaming stays in the original loader for large resources, streamed audio/data, uncacheable paths, and any unknown operation. Before introducing a cached `OpenFile` representation, independently test seek, read element counts, EOF, errors and save-state handle restoration. Simpler first integration: only prefetch known assets to warm the OS page cache while retaining all original reads. Measure whether a second user-space cache actually saves work before adopting it.
4. Defaults: 32 MiB resident blobs, max 4 MiB per file, 128 resident entries, 16 pending hints. The LRU bounds its *own* retained data, not external `shared_ptr` handles or in-flight/demand allocations. Lower limits conservatively where memory pressure is high. Release external handles and clear on iOS memory warnings or background (`clear()` drops queued and cached work; an old in-flight job cannot repopulate). Exclude prefetch from performance mode if profiling shows it steals I/O or CPU from urgent work. Keep available saves and existing game audio unchanged.
5. Monitor `stats()` to measure request hit/miss, successful file reads and bytes (which may come from the OS cache, not physical disk), aggregate I/O nanoseconds, LRU eviction and pending hints. Avoid file path logs in user-visible output. `waitForHints()` is for diagnostics/tests, never needed on the critical UI or game loop.

## Acceptance measurements

On the same actual iPhone and owned title revision, compare stock title-runner settings versus one change at a time: baseline, private extracted bundle, hinted/asset-cached loader, pipeline cache, and actual render target size. Measure time-to-authentic-title and world-map, several map-to-room or battle transitions, warm relaunch, frame-time median/p95 and peak memory, dropped frames, and actual gameplay state/tick consistency after 30/60/120 visual modes. No claim of speedup or higher internal resolution is valid without on-device measurement of the real title and its target textures.

## Portable tests

```
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -pthread -Iinclude tests/asset_read_ahead_test.cpp -o /tmp/cs-assets-test
/tmp/cs-assets-test
```

Synthetic local files verify cache warming, byte equality, LRU limits, eviction-held blob lifetime, memory-pressure discard, malformed paths/outside-root links, missing/large/empty assets, and disabled cache. No copyrighted materials were obtained or tested. No iOS SDK/device run occurred.

## Implemented immutable content path cache

The iOS-only `Runtime/PaintSplashIOS/0003-ios-immutable-content-path-cache.patch` is applied after the content-only mount and save-durability patches by `packaging/prepare-public-binary-link-upstream.sh`. It caches only positive canonical base-content path resolutions in the sealed installed bundle, with 4,096 entries and per-path length bounds. Mod-file lookup retains first priority, missing paths and mod-directory fallback remain uncached, and saves/other mounts are excluded. The filesystem's existing open, read, seek, stat output, and save behavior remain unchanged; the cache eliminates redundant path-resolution metadata checks on repeated asset lookups rather than preloading data or changing timing.

With that patch applied to the pinned upstream source, run:

```sh
python3 Runtime/PaintSplashIOS/immutable_content_path_test.py /path/to/patched/runtime/src/hle/fs.cpp
```

The test compiles the exact resolver with synthetic content and counts metadata queries. It confirmed zero resolver stat calls for 10,000 warm repeated case-insensitive asset lookups, with mod precedence/fallback, save paths, bounded entries, and original bytes preserved. This is not a measurement of real iPad loading time. Cold loads, renderer pipeline stalls, and on-device stutters remain hardware-test items.

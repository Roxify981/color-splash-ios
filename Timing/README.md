# Fixed-rate simulation, independently paced presentation

**Integration source only.** Contains no game implementation, assets or soundtrack. No game's native cadence is assumed. Attach the source adapter first; do not infer ticks per second from the number of video frames.

Build CSDisplayDriver.mm in an ARC-enabled iOS target linked to UIKit and QuartzCore. For faster display links on iPhone, set the Boolean Info.plist key CADisableMinimumFrameDurationOnPhone to true. See [Apple's ProMotion guide](https://developer.apple.com/documentation/quartzcore/optimizing-iphone-and-ipad-apps-to-support-promotion-displays).

## Wiring

1. After successfully preparing the native runtime and feature-verified single-screen game session, create CSDisplayDriver with the engine's fixed 30 or 60 TPS. This parameter is not exposed in Settings. Bind the strong session owner as the driver's weak sink.
2. Implement stepOneFixedTick by sampling the input for the current simulation tick, retaining the previous render snapshot, advancing the engine by exactly one native tick, and storing the new snapshot. Timers, physics and gameplay events belong in this callback, **not** the drawing callback.
3. Implement drawGamePadWithInterpolation: by rendering the GamePad output from the previous/current snapshots using alpha in [0,1). A conventional snapshot interpolator visualizes one simulation tick behind real time. Interpolate suitable continuous transforms; never interpolate discontinuities (teleports, scene cuts, texture-ID changes) or create gameplay input events. A 120 Hz redraw of an unchanged 30/60 Hz texture is *not* new motion. The game's renderer must expose sufficient state, and fixed-rate video/animation may remain at its source cadence.
4. When the content view has a hosting screen and the game is ready, call startOnScreen: with that screen. Stop the driver for background, pause or settings, align both snapshots to the current state, and restart on return. Do not replay the paused interval. Reapplying an FPS preference to a running driver does not reset the clock.
5. Bind the in-game Settings selection (30, 60 or 120) to preferredPresentationFPS. Persist that setting in the app's settings store. Clamp what is requested from the screen but keep the user's preference across devices. The OS may still lower the rate for power/thermal/load reasons, so the menu should say “Up to 120 FPS,” not guarantee 120. A view/application must not own another autonomous render loop.
6. Monitor displayDriverDroppedWallTicks: in diagnostics. On an unexpected live stall, at most eight simulation ticks are run in a callback; excess real time is discarded rather than advancing state without simulating it. This means slow motion in severe overload, not a claim of real-time performance under all conditions. Pausing ahead of backgrounding avoids that case on normal resume.

## Verification

Run: g++ -std=c++17 -Wall -Wextra -Werror -pedantic tests/clock_tests.cpp -o /tmp/cs-timing-test && /tmp/cs-timing-test

Clock tests exercise both simulation rates for 15 minutes of synthetic time at each of five refresh cadences, switching FPS while running, stale/duplicate callbacks, reset, stalls and extreme intervals. No Apple SDK or hardware was available to compile the Objective-C++ layer or measure end-to-end gameplay. On hardware, measure both *unique presented states* and simulation ticks for the same scene across FPS preferences at matched elapsed time, plus pause/resume and thermal rate changes. Hardware performance and the game's renderer are not established by clock tests.

## Integration review

The optional tests/host_clock_integration.cpp passes against colorsplash::Host from the companion runtime-host/include/ColorSplashHost.hpp. Supply that include directory using -I. The test uses a synthetic engine to check a 30/60/120 preference sequence, exact native tick count, missing drawables, overlapping pause reasons and a fresh resume timestamp. This verifies the interface contract, not the game.

The [Paint Splash Android project](https://github.com/SomeComputerGuy/paintsplash#frame-rate) reports 60/120 interpolated images for the camera and Mario, but other characters remain at 30 and turning around can produce artifacts. Its README lists built-in frame generation on a physical single-display phone as unverified. The [SplashComp macOS project](https://github.com/Kavsta/SplashComp) reports a 30 FPS presentation cap. Neither result establishes the authoritative internal simulation tick rate or an externally callable tick interface. To integrate a guest-owned event loop, expose distinct simulation-step and state-sampling hooks at confirmed boundaries, or leave the native guest clock untouched and use only the display layer for presentation. Do not run two competing clocks.

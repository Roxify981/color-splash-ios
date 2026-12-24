# GamePad-only Metal display
Independent source for the iOS host, not a port, runnable app, emulator or game. No game executable, assets, music, generated functions, or device signing material is included.

## Build into an iOS app
Add CSGamePadMetalSurface.m (ARC), CSViewport.c, and CSGamePadDisplay.metal to the *app target's* Compile Sources. Include the headers. Link Metal, QuartzCore and UIKit. The Metal shader must be in the app's default Metal library. This view does not compile shaders from text at app launch. It creates a pipeline state when the view is initialized; this is distinct from compiling the game.

## Connect the native backend
1. At scene startup for the main application window, create CSGamePadMetalSurface with the game's active logical GamePad width/height and the renderer's Metal device. Pin it to the game presentation area. It centers and aspect-fits the image, without cropping. Start the backend automatically; there is no title picker or launch button in this component.
2. Set the actual game's off-TV play state (where supported) in the native adapter. The compositor cannot make an unmodified game render off-TV play simply by hiding the TV texture. Supply only the GamePad output; never create a TV window/selector. This does not control iOS system-level screen mirroring.
3. In the presentation callback, render the current interpolated state to a resolved single-sample 2D GamePad texture. Encode production before consumption in the same Metal command buffer, ending any current encoder first. The fragment sample must produce linear/sRGB-primary RGB, e.g. use an sRGB texture view for sRGB-encoded bytes. Use encodeGamePadTexture:inCommandBuffer: on the main thread, with no active encoder and before committing that buffer. Commit after the call. Do not tick the simulation there. The caller manages producer and GPU resource lifetimes. Handle NO by skipping that presentation and try on the next presentation callback, without stepping the simulation again.
4. Overlay controls/settings above the surface. Call [touch locationInView:surface], then mapLocalPoint:toGamePadX:y: to route unclaimed touches to the GamePad stylus. Bounds are view-local points, not screen pixels. Ignore downs on bars and cancel an active contact on exit, suspension, or opening Settings. Keep editable control buttons and Settings gear inside the safe area and consume those touches first; don't forward them as stylus. No TV toggle exists.
5. Validate on Apple hardware: color/UV orientation, actual off-TV play (including battle/card input), translucent controls and touch pass-through, letterboxing on iPad/iPhone, device rotation, resize, app resume, and A/B cadence by counting distinct presented frames, not callbacks. Exact game rates are not inferred by this library.

## Verified
Portable C99 viewport mapping compiled with GCC using the following strict flags; edge cases and all 409,920 GamePad pixel-center round-trips passed on Linux. Objective-C and Metal source have not been built or executed with Xcode, and a game-supplied drawable has not been available.

    cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 CSViewport.c test_viewport.c -lm -o viewport-test
    ./viewport-test

API references: [Apple Metal viewport](https://developer.apple.com/documentation/metal/mtlviewport); [CAMetalLayer](https://developer.apple.com/documentation/quartzcore/cametallayer).

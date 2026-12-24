# Title-rendered display settings backend

The user requires **all settings in actual Color Splash game menus**, not a host or emulator screen, game-styled wrapper, UIKit sheet, or separate Start page. This original portable backend contains no title assets, UI patches, native page implementation or code that guesses guest IDs. The caller must supply verified events from a new genuine native game menu page.

## Verified public upstream source review

Pinned Paint Splash public MPL-2.0 commit c0ccf4b74c224f4e2957e64863a008fbdd6612cc:
- [game_menu.cpp](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/game_menu.cpp) supplies title-specific hooks that trigger the existing native Game Menu in-level and on the map; it does not construct a settings page.
- [menu_pad.cpp](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/menu_pad.cpp) recognizes existing Status, Cards, Items and Help pages and routes native UI input. It does not define new FPS or resolution menu rows. The existing native game state flags are not proof of a new page's lifecycle.
- [settings_button.cpp](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/settings_button.cpp) detects safe points on map/in-level; [game_state.cpp](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/game_state.cpp) uses its rule to set kSettings. This is the separate host settings-button availability signal, **not** a native settings page existence/active flag.
- [desktop/menu.cpp](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/desktop/menu.cpp) and [ui/settings_view.h](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/ui/settings_view.h) implement a host-drawn wrapper settings page. They must not be represented as the real game menu.
- [vk_window.h](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/src/vk/vk_window.h) supplies the original renderer's FPS generation and DRC/internal render scale request APIs. The existing independent Resolution/ and PaintSplashDisplay/ modules implement the device-cap/thermal/memory policy.

## Wiring

A source-level title menu implementation will need a new Settings entry in the genuine Game Menu, the title's own layout/widget/text resources and event handlers, plus native back navigation and actual title-rendered touch/controller selection. Identify exact structures and resource IDs in authorized, hash-matched title data before generating any AOT hook, not by assuming existing native page indexes or patching the wrapper. Do not add an iOS modal fallback. A title-native visual validation requires the actual supported release and iOS native runner.

Instantiate one CSTitlePageGate (TitlePageGate) per serialized host settings owner, shared by TitleVideoSettings and TitleModActions and the control page bridge. Do not instantiate an independent gate per page: exactly one actual title page is active. Instantiate TitleVideoSettings with this shared gate. Provide a TitleVideoTarget with atomic persistence and renderer request queue. Read current preferences from app-private preference storage at boot; restoreAtBoot queues default 30 FPS and 1x render resolution if no previous stored preference is available. Treat requests as typed configuration, not writable guest code.

Dispatch only from the new verified native page's own action handler:
- Use monotonically increasing, process-local nonzero page generations, openVerifiedTitlePage at the real page entry, activate(page,row,index) after a native selection, closeTitlePage on its real exit; invalidatePage on scene/focus/reset. Reject stale page IDs. The context API is a stale-event guard, not a fabricated guest hook or proof of a title page. Read current() to update the native checkmarks/status. Store failure leaves prior settings applied.
- FPS index choices: 30 (original), up to 60, up to 120. Guest-owned GX2 pacing and native game ticks stay unchanged. Device/renderer capability can lower the output. Labels must not promise unique frames in unsupported scenes.
- GamePad resolution choices align with the existing allocation policy: Auto, 1x, 1.25x, 1.5x, 2x, 2.5x, 3x. At native 854x480, this corresponds to 480/600/720/960/1200/1440p. Requested quality and actual allocation are different; show effective quality when limited. There is no TV/display switch or native-tick setting.
- PaintSplashTitleRenderer queues only verified upstream renderer generation settings and the chosen quality cap. Its updateScale receives real GPU/presentation/memory observations and calls CSRenderScale plus PaintSplashDisplay::applyInternalScale with checked effective percent. Never send choice 0 (Auto) as pixel scale or bypass headroom/thermal limits. Existing display adapter owns internal DRC/TV-shaped effect resources; TV output remains disabled. Do not set both FPS APIs concurrently: this backend owns renderer generation choice; the main-thread display callback only applies the iOS display hint.
- Integrate the controls team's existing profile/remap/keyboard capture and touch editing state behind analogous verified native menu actions, not the UIKit editor prototype. Clear stale held input when opening/closing/capture focus, distinguish map/game input, and test bindings, icons, and back/cancel inside the genuine title page.

## Deterministic tests

Run in Timing/TitleMenuBridge:

    c++ -std=c++17 -Wall -Wextra -Werror -pedantic tests/title_video_test.cpp -o /tmp/title-video-test
    /tmp/title-video-test

Passes persisted data sanitization, page generation lifecycle, rejected stale/invalid events, device cap, successful/failed preferences and independent FPS/scale state.

The original tests/renderer_adapter_test.cpp links recording function doubles against verified, public upstream interface declarations and companion display policy. Use the pinned runtime/src include path (provides game_state.h, one_picture.h and vk/vk_window.h) and package folders:

    root=../..
    cc -std=c99 -Wall -Wextra -Werror -pedantic -c "$root/Resolution/CSRenderScale.c" -o /tmp/cs-title-render-scale.o
    c++ -std=c++17 -Wall -Wextra -Werror -pedantic -I"/path/to/verified/paintsplash/runtime/src" \
        -I"$root/Resolution" -I"$root/Display" -I"$root/PaintSplashDisplay" \
        tests/renderer_adapter_test.cpp /tmp/cs-title-render-scale.o -o /tmp/title-renderer-adapter-test
    /tmp/title-renderer-adapter-test

Passes requested 3x rejected by zero extra memory budget, successful 3x when measured headroom allows, pressure drop to 1x, Auto (not zero allocation) and retained cooldown. This is a narrow, tested source seam, not actual title menus or iOS renderer execution. No protected title/music files supplied or fetched.

## Native title Mods page and Files import

CSTitleModActions.hpp is an independent action/operation-state contract. No file access, parsing, conversion, cache implementation or overlay lookup is duplicated here. The same shared TitlePageGate enforces exclusive video/mod/controls page context; action events require actual title page generations, and cross-page and stale IDs are denied. Native mod page construction remains part of the missing verified title UI layout and action hook.

Map the native game's "Import Mods" item to activate(page,importFromFiles). NativeModTarget::chooseFiles(op) hands off to the explicit Apple Files document picker on the iOS main thread, and only that picker is outside the game-rendered UI. The build team's Swift importer owns authorized picker access/staging/validation. Do not invoke it while booting the game or otherwise without the current native menu action. Match operation ID through didSelectFiles(op) and complete(op,result); a cancelled picker does not install anything. If the user copies a compatible pack into the app's designated Files-visible drop folder, the latest requirement is automatic discovery, validation and default use at the next title-safe resource reload, without a mandatory menu click. The host's bounded automatic policy calls scanAtSafePoint() on a safe launch/resume/reload or changed drop set, not every frame. No settings page is required for this authorized automatic operation. It invokes scanDroppedAtSafePoint(op), which must enforce all existing title, path, data-format and conversion limits. A ready compatible validated drop defaults active unless persistent explicit user disable exists. Recheck opt-out at publication; a disable supersedes an already queued automatic enable. The actual native selection activate(page,importDiscovered,candidateID) remains for a reviewed candidate, such as an unverified/bare pack requiring confirmation. Never interpret guest IDs as paths.

If the staged pack lacks target metadata and the importer requires confirmation, call requireTargetConfirmation(op). Show a pending target confirmation when the real game menu returns. The guest-native handler calls confirmTarget(page,op,accept) after user selection, and the importer revalidates exact current title/revision before commit. Rejecting cancels staged work. Do not show a wrapper Settings page or silently assume the target. Incompatible packs stay disabled, and no code, executable patches, keys or arbitrary protected material are synthesized.

A manually picked pack can remain installed disabled for explicit review. If manual conversion is needed and available, return requiresExplicitConversion and expose a native “Convert” action. activate(page,convertOnce,mod) is accepted only for a compatible pack needing conversion, not a cache-ready or enabled pack. For a validated compatible dropped pack, the user explicitly wants automatic use: backend may invoke the trusted supported data converter automatically once per validated source digest/target/converter identity, default enable after successful conversion and safe reload, and never re-convert a verified cache. Do not auto-convert or activate an unknown, incompatible or unconfirmed pack. User-disabled identity persists across scans, restarts and cache rebuilds; explicit native enable clears opt-out only for a compatible valid pack. Conversion remains optional and data-only, not runtime executable generation. Failures leave previous snapshot untouched and surface in the native Mods page catalog.

Opaque ModId maps to the importer's stable installed descriptor; never use display text or an untrusted guest string as a filesystem path. inspect supplies compatibility, actual active flag, persistent activation preference, pending-overlay-change flag and status (validating, converting, review, queued, active, disabled, failed) from authoritative catalog/snapshot. Do not conflate staged data with an active overlay. Native enable/disable or move-earlier/later calls changeOverlay at the runtime's safe asset reload barrier. It must preserve prior immutable snapshot on failure and rebuild priority as low-to-high/last-wins. Report queuedForReload rather than claiming a mod became active before the new snapshot is confirmed; inspect.pendingOverlayChange blocks conflicting repeated requests while reload is pending; explicit Disable can supersede a queued activation and must persist the opt-out even if the mod was not active yet. Asset changes might need title reload, not recompile. No TV switching.

Picker/background notifications can invalidate the native page but do not cancel a previously approved import. Backend completion comes back to the serialized owner with its original operation ID, and must match currently pending action/phase. Refresh the native menu via catalog snapshot after the next actual title page entry. No stale completion triggers a new operation. Reset/title identity change invalidates the page; the backend must additionally reject or cancel operations that no longer match that resolved title identity before publishing any result.

Test:
    c++ -std=c++17 -Wall -Wextra -Werror -pedantic tests/title_mod_actions_test.cpp -o /tmp/title-mod-actions-test
    /tmp/title-mod-actions-test

Passed with recording backend: shared exclusive page lifecycle, stale actions, explicit picker, picker dismissal/reopening, native confirmation, no automatic action from a manual picker, authorized automatic safe-point scan independently of page, cache-ready duplicate conversion ignored, explicit opt-out supersedes queued activation, stale asynchronous completion ignored, applied versus queued reload status, and rejecting conflicts/failure. Real guest native menu, Swift Files access, asset conversion and runtime snapshot integration are separate unverified platform steps.

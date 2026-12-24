# AOT build and link review

This review concerns the proposed native engine path, not a proven engine. No
game input, linked AOT archive, iOS SDK or Apple-device execution was available
when it was written.

## Upstream gaps

The pinned Paint Splash source at c0ccf4b74c224f4e2957e64863a008fbdd6612cc
declares a static-table interface in runtime/include/recomp_table.h. That
declaration is not evidence a current static generator can produce the full
title. Its device build setup uses LLVM 20.1.8 and a runtime code-cache loader;
the legacy tools/recomp/recomp.py is referenced in comments but was not
available in the inspected public source. The host compiler path and app target
must be separate. Do not merely change a macOS or Android target's SDK and
assume the loader, code generation and dependencies have become native iOS.

- Build the generation tool on the Mac for the Mac host, with the required LLVM
  release. Compile the guest helper IR and generate native objects for the
  exact **arm64-apple-ios minimum-OS** target and its data layout, not for the
  generating Mac. The target triple, calling conventions, bitcode/compiler
  compatibility and struct layouts must agree across all generated objects and
  C/C++ runtime declarations. Validate tail calls and callee-preservation
  behavior using actual generated code and iPhoneOS Clang. Do not silently
  change floating-point/NaN semantics through unsafe optimization flags.
- Emit the real per-title function/import tables plus entry point from that
  same verified revision. Provide their C linkage exactly once. The static
  library provider must replace the dynamic-cache loader's definitions rather
  than link alongside them. Table entries must refer to genuine linked
  functions; nonzero counts, entry point resolution, unique addresses and
  imports agreeing with the actual title's initial state matter. No stubbed
  missing functions or fabricated guest assets.
- Verify the renderer, window state, audio, filesystem and guest scheduler are
  actually iOS-compatible. Every third-party dependency must be built for
  iPhoneOS, not the macOS or simulator ARM64 slice. Put approved immutable
  runtime data in the application bundle; initialization data must be provided
  without performing new guest-code compilation on the phone. iOS saves and
  settings belong in the writable app sandbox.
- The candidate's fixed guest-memory window and Apple desktop-only platform
  functions need their own stock-iOS implementation/verification; a successful
  simulator or desktop run cannot establish memory/lifecycle support on iPhone.
  Do not assume an expanded address-space capability is available for every
  intended device or profile.
- If the original guest scheduler owns the authoritative update cadence, leave
  it as the sole clock and make the iOS display driver presentation-only. Never
  call a synthetic tick loop concurrently with the native guest scheduler.
  Distinguish repeated draws from actual interpolated game frames.

## Next evidence gates (private Mac)

1. Pin the title fingerprint and upstream revision. Generate the AOT objects
   and table provider on the build computer before Xcode builds the real
   target. Confirm the output and intended app deployment target agree. For
   independently compiled source, select the iPhoneOS SDK and
   arm64-apple-ios<minimum-version> via the SDK's Clang driver; an arm64 Mach-O
   carrying macOS or iOS-simulator build-version metadata is the wrong output
   regardless of CPU architecture.
2. Inspect the generated static library with Xcode's tools:
   `xcrun lipo -info LIBRARY.a` checks architecture, not target platform;
   `xcrun otool -l LIBRARY.a` checks the member objects' build-version load
   commands for iOS (not macOS or iOS Simulator) and deployment compatibility;
   `xcrun nm -gU LIBRARY.a` shows defined external symbols, including the
   provider's dispatch-table/count/entry-point symbols. Review real table and
   function symbol coverage against the build manifest. Keep those reports
   private. A successful archive with no real AOT library is not the title.
3. Link the genuine table provider from the real engine initialization path.
   Prefer explicit references instead of relying on static constructors or
   disabling all Release dead stripping. The archive script generates the
   Release link map; confirm provider and generated functions were actually
   incorporated, the dynamic recompilation path is excluded, and no unresolved
   title symbols or desktop framework dependencies remain. Use
   `xcrun otool -L APP_EXECUTABLE` and
   `xcrun vtool -show-build APP_EXECUTABLE` on the finished executable to
   check its platform/dependencies. The structural IPA validator adds format,
   metadata, asset catalog and signing-package checks; it does not check game
   semantics or certificate validity.
4. Run the real signed IPA on intended physical iPhone/iPad models. The first
   cold boot after installation must reach the genuine title automatically,
   without a loader UI or a recompiling stage; launch again without debugger.
   Verify guest memory initialization, actual off-TV battles and maps,
   controls, saves, settings changes, pause/resume, and the measured native
   tick cadence across presentation settings. Only then claim a playable
   title. A successful Linux synthetic test or arm64 simulator build cannot
   substitute for this gate.

References: [Xcode device/simulator architecture distinctions](https://developer.apple.com/documentation/technotes/tn3117-resolving-build-errors-for-apple-silicon),
[Apple binary platform variants](https://developer.apple.com/documentation/xcode/creating-a-multiplatform-binary-framework-bundle),
[LLVM target machine](https://llvm.org/docs/doxygen/classllvm_1_1TargetMachine.html),
[Xcode build settings and link maps](https://developer.apple.com/documentation/xcode/build-settings-reference),
[upstream pinned dispatch-table declaration](https://github.com/SomeComputerGuy/paintsplash/blob/c0ccf4b74c224f4e2957e64863a008fbdd6612cc/runtime/include/recomp_table.h).

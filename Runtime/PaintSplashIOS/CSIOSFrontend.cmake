# Original native frontend wiring. Invoke only for the actual iPhoneOS Release
# target after the audited local device dependencies have been registered.
# Never downloads or supplies title files. The exact private AOT Settings hook
# source is separate from this public code-only module.
if(NOT CMAKE_GENERATOR STREQUAL "Xcode" OR NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    message(FATAL_ERROR "Native frontend requires iPhoneOS/Xcode.")
endif()
if(NOT IS_ABSOLUTE "${CS_IOS_NATIVE_SETTINGS_DIR}" OR NOT IS_DIRECTORY "${CS_IOS_NATIVE_SETTINGS_DIR}")
    message(FATAL_ERROR "Supply the private matching native title Settings hook source directory.")
endif()
foreach(_private IN ITEMS CSNativeSettingsGuest.cpp CSNativeSettingsGuest.hpp CSNativeSettingsDialog.h CSNativeSettingsDialogModel.hpp hooks_cs_ios_native_settings.txt native_settings_site_receipt.json CSNativeTutorialGuest.cpp CSNativeTutorialGuest.hpp hooks_cs_ios_tutorial_prompts.txt tutorial_site_receipt.json)
    if(NOT EXISTS "${CS_IOS_NATIVE_SETTINGS_DIR}/${_private}")
        message(FATAL_ERROR "Missing private verified title Settings hook input: ${_private}")
    endif()
endforeach()
if(NOT _cs_actual_rpx_sha)
    message(FATAL_ERROR "Missing verified real title identity for native guest hooks.")
endif()
# Ensure actual static generated objects reference every new title Settings and
# tutorial site, not just that the app happens to define callback functions.
execute_process(COMMAND xcrun --sdk iphoneos nm -u "${CS_AOT_ARCHIVE}" RESULT_VARIABLE _cs_sites_rc OUTPUT_VARIABLE _cs_archive_undefs ERROR_VARIABLE _cs_sites_error)
if(NOT "${_cs_sites_rc}" STREQUAL "0")
    message(FATAL_ERROR "Could not inspect native hook references in actual device archive.")
endif()
foreach(_receipt IN ITEMS native_settings_site_receipt.json tutorial_site_receipt.json)
    file(READ "${CS_IOS_NATIVE_SETTINGS_DIR}/${_receipt}" _cs_receipt_json)
    string(JSON _cs_hook_sha ERROR_VARIABLE _cs_receipt_error GET "${_cs_receipt_json}" rpx_sha256)
    if(NOT _cs_receipt_error STREQUAL "NOTFOUND" OR NOT _cs_hook_sha STREQUAL _cs_actual_rpx_sha)
        message(FATAL_ERROR "Private title hook receipt does not match the actual verified executable.")
    endif()
    string(JSON _cs_site_count LENGTH "${_cs_receipt_json}" sites)
    if(_cs_site_count LESS 1)
        message(FATAL_ERROR "Title native hook receipt has no sites.")
    endif()
    math(EXPR _cs_last_site "${_cs_site_count}-1")
    foreach(_idx RANGE 0 ${_cs_last_site})
        string(JSON _cs_site_addr GET "${_cs_receipt_json}" sites ${_idx} address)
        string(REGEX REPLACE "^0x" "" _cs_site_addr "${_cs_site_addr}")
        string(TOUPPER "${_cs_site_addr}" _cs_site_addr)
        if(NOT _cs_archive_undefs MATCHES "_site_${_cs_site_addr}([^0-9A-Fa-f]|$)")
            message(FATAL_ERROR "Actual device archive lacks a required title hook reference.")
        endif()
    endforeach()
endforeach()
unset(_cs_archive_undefs)
file(SHA256 "${CS_IOS_NATIVE_SETTINGS_DIR}/CSNativeSettingsDialog.h" _cs_private_dialog_sha)
file(SHA256 "${CS_SUPPORT_DIR}/Timing/TitleMenuBridge/CSNativeSettingsDialog.h" _cs_dialog_sha)
if(NOT _cs_private_dialog_sha STREQUAL _cs_dialog_sha)
    message(FATAL_ERROR "Private title Settings hook and native page provider dialog ABIs differ.")
endif()
file(READ "${CMAKE_SOURCE_DIR}/runtime/src/battle_marks.cpp" _cs_native_text)
if(NOT _cs_native_text MATCHES "cs_native_settings_override_text" OR NOT _cs_native_text MATCHES "CS_NATIVE_TITLE_SETTINGS")
    message(FATAL_ERROR "Apply the matching private title native Settings text-hook patch before the full app build.")
endif()

# Explicit source lists prevent prototype/demo/test sources entering the app.
set(_cs_native_sources
    "${CS_SUPPORT_DIR}/PaintSplashDisplay/iOS/CSIOSNativeWindow.mm"
    "${CS_SUPPORT_DIR}/PaintSplashDisplay/iOS/CSIOSGamePadView.mm"
    "${CS_SUPPORT_DIR}/PaintSplashDisplay/iOS/CSIOSRenderTelemetry.cpp"
    "${CS_SUPPORT_DIR}/Timing/PaintSplashAdaptation/CSPaintSplashDisplayClock.mm"
    "${CS_SUPPORT_DIR}/Display/CSViewport.c"
    "${CS_SUPPORT_DIR}/Resolution/CSRenderScale.c"
    "${CS_SUPPORT_DIR}/Pointer/CSPointerArbiter.c"
    "${CS_SUPPORT_DIR}/ControlsBridge/CSPaintInput.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSNativeInputBridge.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSControlsMailbox.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSIOSAccessories.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSTitlePromptRegistry.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSTitleControlRows.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSTitleControlsPage.cpp"
    "${CS_SUPPORT_DIR}/ControlsNative/CSIOSInputCoordinator.swift"
    "${CS_SUPPORT_DIR}/ControlsNative/CSIOSAccessoryDriver.swift"
    "${CS_SUPPORT_DIR}/Timing/TitleMenuBridge/CSIOSNativeModsPage.cpp"
    "${CS_SUPPORT_DIR}/Runtime/Mods/CSIOSNativeModProvider.cpp"
    "${CS_IOS_NATIVE_SETTINGS_DIR}/CSNativeSettingsGuest.cpp"
    "${CS_IOS_NATIVE_SETTINGS_DIR}/CSNativeTutorialGuest.cpp")
set(_cs_pad_root "${CS_SUPPORT_DIR}/PadControls/Sources")
set(_cs_archive_root "${CS_SUPPORT_DIR}/ModImport/Sources")
set(_cs_pad_swift
    "${_cs_pad_root}/PadControls/ControlProfile.swift"
    "${_cs_pad_root}/PadControls/ControlOverlay.swift"
    "${_cs_pad_root}/PadControls/ControllerMapper.swift"
    "${_cs_pad_root}/PadControls/TitleControlsModel.swift")
set(_cs_mod_swift
    "${_cs_archive_root}/CSModImport/ArchiveInput.swift"
    "${_cs_archive_root}/CSModImport/PackLayout.swift"
    "${_cs_archive_root}/CSModImport/PackStore.swift"
    "${_cs_archive_root}/CSModImport/FilesPicker.swift"
    "${_cs_archive_root}/CSModImport/IOSCompatibilityChecker.swift"
    "${_cs_archive_root}/CSModImport/IOSAutomaticModScanner.swift"
    "${_cs_archive_root}/CSModImport/IOSNativeModPicker.swift")
foreach(_src IN LISTS _cs_native_sources _cs_mod_swift _cs_pad_swift)
    if(NOT IS_ABSOLUTE "${_src}" OR NOT EXISTS "${_src}")
        message(FATAL_ERROR "Missing actual native source: ${_src}")
    endif()
endforeach()

# Swift module imports for the two original C shims. Generated maps contain
# only these local controlled header references, no external module paths.
set(_cs_module_root "${CMAKE_CURRENT_BINARY_DIR}/cs_native_modules")
file(MAKE_DIRECTORY "${_cs_module_root}/PadInputState" "${_cs_module_root}/CSArchiveShim")
configure_file("${_cs_pad_root}/PadInputState/include/PadInputState.h" "${_cs_module_root}/PadInputState/PadInputState.h" COPYONLY)
configure_file("${_cs_archive_root}/CSArchiveShim/include/CSArchiveShim.h" "${_cs_module_root}/CSArchiveShim/CSArchiveShim.h" COPYONLY)
file(WRITE "${_cs_module_root}/PadInputState/module.modulemap" "module PadInputState { header \"PadInputState.h\" export * }\n")
file(WRITE "${_cs_module_root}/CSArchiveShim/module.modulemap" "module CSArchiveShim { header \"CSArchiveShim.h\" export * }\n")
set(_cs_mod_abi "${_cs_archive_root}/CSIOSModCompatibilityABI")
if(NOT EXISTS "${_cs_mod_abi}/module.modulemap")
    message(FATAL_ERROR "Real mod catalog/compatibility Swift-Clang ABI is missing.")
endif()

add_library(cs_pad_input_state STATIC "${_cs_pad_root}/PadInputState/PadInputState.c")
target_include_directories(cs_pad_input_state PUBLIC "${_cs_module_root}/PadInputState")
add_library(PadControls STATIC ${_cs_pad_swift})
set_target_properties(PadControls PROPERTIES
    XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
    XCODE_ATTRIBUTE_DEFINES_MODULE YES
    XCODE_ATTRIBUTE_PRODUCT_MODULE_NAME PadControls
    XCODE_ATTRIBUTE_SWIFT_INCLUDE_PATHS "$(inherited) \"${_cs_module_root}/PadInputState\"")
target_include_directories(PadControls PRIVATE "${_cs_module_root}/PadInputState")
target_link_libraries(PadControls PUBLIC cs_pad_input_state)

add_library(cs_archive_shim STATIC "${_cs_archive_root}/CSArchiveShim/CSArchiveShim.c")
target_include_directories(cs_archive_shim PUBLIC "${_cs_module_root}/CSArchiveShim" PRIVATE "${CS_IOS_ARCHIVE_INCLUDE}")
target_link_libraries(cs_archive_shim PUBLIC archive_static)
add_library(CSModImport STATIC ${_cs_mod_swift})
set_target_properties(CSModImport PROPERTIES
    XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
    XCODE_ATTRIBUTE_DEFINES_MODULE YES
    XCODE_ATTRIBUTE_PRODUCT_MODULE_NAME CSModImport
    XCODE_ATTRIBUTE_SWIFT_INCLUDE_PATHS "$(inherited) \"${_cs_module_root}/CSArchiveShim\" \"${_cs_mod_abi}\"")
target_include_directories(CSModImport PRIVATE "${_cs_module_root}/CSArchiveShim" "${_cs_mod_abi}")
target_link_libraries(CSModImport PUBLIC cs_archive_shim)

set(CS_IOS_SWIFT_BRIDGING_HEADER "${CS_SUPPORT_DIR}/ControlsNative/CSNativeInputBridging.h")
set(CS_IOS_APP_SWIFT_INCLUDE_PATHS "$(inherited) $(BUILT_PRODUCTS_DIR) \"${_cs_module_root}/PadInputState\" \"${_cs_module_root}/CSArchiveShim\" \"${_cs_mod_abi}\"")
set(CS_IOS_FRONTEND_INCLUDE_DIRS "${CS_IOS_NATIVE_SETTINGS_DIR}" "${CS_SUPPORT_DIR}/Display" "${_cs_module_root}/PadInputState" "${_cs_module_root}/CSArchiveShim" "${_cs_mod_abi}")
list(APPEND CS_IOS_FRONTEND_SOURCES ${_cs_native_sources})
list(REMOVE_DUPLICATES CS_IOS_FRONTEND_SOURCES)
list(APPEND CS_IOS_ADAPTER_TARGETS PadControls CSModImport)
list(REMOVE_DUPLICATES CS_IOS_ADAPTER_TARGETS)

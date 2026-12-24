# Original iPhoneOS integration target for Paint Splash pinned c0ccf4b74.
# Included only by the exact root CMake patch. Local, previously audited native
# dependency registration is required; this module downloads nothing.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" OR NOT CMAKE_GENERATOR STREQUAL "Xcode" OR NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64" OR NOT CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS "15.0")
    message(FATAL_ERROR "Configure explicit Xcode iPhoneOS arm64, iOS 15+ deployment.")
endif()
string(TOLOWER "${CMAKE_OSX_SYSROOT}" _cs_sdk)
if(NOT _cs_sdk MATCHES "iphoneos")
    message(FATAL_ERROR "A simulator or macOS target is not a distributable IPA.")
endif()
option(CS_IOS_PRIVATE_BINARY_LINK_ONLY "Private no-resource device binary link proof, not an IPA" OFF)
foreach(_arg IN ITEMS CS_SUPPORT_DIR CS_AOT_ARCHIVE CS_MOLTENVK_XCFRAMEWORK CS_IOS_DEPENDENCIES_CMAKE CS_IOS_INFO_PLIST)
    if(NOT DEFINED ${_arg} OR NOT IS_ABSOLUTE "${${_arg}}" OR NOT EXISTS "${${_arg}}")
        message(FATAL_ERROR "Provide absolute local ${_arg}; the actual target cannot be configured without every required input.")
    endif()
endforeach()
if(NOT DEFINED CMAKE_XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER OR NOT CMAKE_XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER)
    message(FATAL_ERROR "Provide the actual provisioning bundle identifier for normal iOS signing.")
endif()
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
if(CS_IOS_PRIVATE_BINARY_LINK_ONLY)
    # Local authorized private binary-link stage only. There is no actual title
    # resource/icon assembly, launch or installer export at this stage.
    if(CS_IOS_GAME_ROOT OR CS_IOS_ASSET_CATALOG)
        message(FATAL_ERROR "Binary-link-only stage must not receive title resources or icon catalog; use full private app mode for assembly.")
    endif()
    if(NOT IS_ABSOLUTE "${CS_IOS_LINK_BINDING}" OR NOT EXISTS "${CS_IOS_LINK_BINDING}" OR NOT IS_ABSOLUTE "${CS_IOS_NATIVE_SETTINGS_DIR}" OR NOT IS_DIRECTORY "${CS_IOS_NATIVE_SETTINGS_DIR}")
        message(FATAL_ERROR "Binary-link-only requires the owner-workspace verified private AOT/hook binding and exact private hook directory.")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${CS_SUPPORT_DIR}/Runtime/PaintSplashIOS/private_link_binding.py" verify
        --archive "${CS_AOT_ARCHIVE}" --settings "${CS_IOS_NATIVE_SETTINGS_DIR}" --binding "${CS_IOS_LINK_BINDING}" --inspect-device-nm
        RESULT_VARIABLE _cs_binding_rc OUTPUT_VARIABLE _cs_actual_rpx_sha OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT "${_cs_binding_rc}" STREQUAL "0")
        message(FATAL_ERROR "Private binary-link input binding failed; do not substitute a synthetic title.")
    endif()
    file(WRITE "${CMAKE_BINARY_DIR}/CS_PRIVATE_BINARY_LINK_ONLY.txt" "Unsigned private device binary link only. No Game resources, icon, installable app or IPA.
")
else()
    foreach(_arg IN ITEMS CS_IOS_GAME_ROOT CS_IOS_ASSET_CATALOG)
        if(NOT DEFINED ${_arg} OR NOT IS_ABSOLUTE "${${_arg}}" OR NOT EXISTS "${${_arg}}")
            message(FATAL_ERROR "Complete private app mode requires absolute local ${_arg}.")
        endif()
    endforeach()
    if(NOT IS_DIRECTORY "${CS_IOS_ASSET_CATALOG}/AppIcon.appiconset" OR NOT EXISTS "${CS_IOS_ASSET_CATALOG}/AppIcon.appiconset/Contents.json")
        message(FATAL_ERROR "Provide the actual user-supplied icon in a private Assets.xcassets/AppIcon.appiconset catalog.")
    endif()
    if(NOT IS_DIRECTORY "${CS_IOS_GAME_ROOT}/content" OR NOT EXISTS "${CS_IOS_GAME_ROOT}/code/main.rpx" OR NOT IS_DIRECTORY "${CS_IOS_GAME_ROOT}/meta")
        message(FATAL_ERROR "Provide the complete matching privately supplied extracted game root. Do not fetch/replace title data.")
    endif()
    file(SHA256 "${CS_IOS_GAME_ROOT}/code/main.rpx" _cs_actual_rpx_sha)
endif()
# No external code packs in this target: offline AOT uses only the exact
# reviewed built-ins with an empty external pack directory. Data overlay is separate.
if(DEFINED CS_IOS_FIXED_PATCH_ROOT)
    message(FATAL_ERROR "Do not provide external patch folders to the device application.")
endif()
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/runtime/src/recomp/cs_ios_static_loader.cpp")
    message(FATAL_ERROR "Apply audited static AOT loader adaptation first; runtime compiler is not a fallback.")
endif()
# Native mod index is linked only through the verified content-only patch.
file(READ "${CMAKE_SOURCE_DIR}/runtime/src/packs.cpp" _cs_packs_source)
file(READ "${CMAKE_SOURCE_DIR}/runtime/src/hle/fs.cpp" _cs_filesystem_source)
if(NOT _cs_packs_source MATCHES "cs_ios_content_mods::file" OR NOT _cs_filesystem_source MATCHES "cs_ios_content_mods::writableGuestPath")
    message(FATAL_ERROR "Apply the verified iOS content-only mount patch before configuring the game target.")
endif()
if(NOT _cs_filesystem_source MATCHES "cs_native_save::closeCommit" OR NOT _cs_filesystem_source MATCHES "cs_native_save::flushDurable")
    message(FATAL_ERROR "Apply the verified native save durability patch before configuring the game target.")
endif()
enable_language(OBJC OBJCXX Swift)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CS_SUPPORT_DIR}/Runtime/PaintSplashIOS/resolve_moltenvk.py" "${CS_MOLTENVK_XCFRAMEWORK}" --deployment "${CMAKE_OSX_DEPLOYMENT_TARGET}"
    RESULT_VARIABLE _cs_mvrc OUTPUT_VARIABLE _cs_mvfw ERROR_VARIABLE _cs_mverr OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT "${_cs_mvrc}" STREQUAL "0")
    message(FATAL_ERROR "${_cs_mverr}")
endif()
# Explicit local dependency registration. This is NOT an automatic remote setup
# script; builder must audit exact versions, dynamic framework embedding and
# static iPhoneOS target architecture/linkage before supplying it.
include("${CS_IOS_DEPENDENCIES_CMAKE}")
foreach(_dep IN ITEMS CS_IOS_VOLK_SOURCE CS_IOS_VOLK_INCLUDE CS_IOS_VULKAN_INCLUDE CS_IOS_VMA_INCLUDE CS_IOS_GLSLANG_INCLUDE CS_IOS_ARCHIVE_INCLUDE CS_IOS_FFMPEG_INCLUDE)
    if(NOT DEFINED ${_dep} OR NOT IS_ABSOLUTE "${${_dep}}" OR NOT EXISTS "${${_dep}}")
        message(FATAL_ERROR "Audited dependencies registration must define ${_dep} as an existing absolute local path.")
    endif()
endforeach()
foreach(_target IN ITEMS glslang glslang-default-resource-limits SPIRV SDL3::SDL3 archive_static ZLIB::ZLIB cs_ios_avcodec cs_ios_avutil)
    if(NOT TARGET "${_target}")
        message(FATAL_ERROR "Missing real device dependency target ${_target}.")
    endif()
endforeach()
file(READ "${CMAKE_SOURCE_DIR}/runtime/src/vk/vk_surfaces.cpp" _cs_render_budget_source)
if(NOT _cs_render_budget_source MATCHES "cs_ios_render_budget_publish" OR NOT _cs_render_budget_source MATCHES "CS_IOS_RENDER_TELEMETRY")
    message(FATAL_ERROR "Apply the verified iOS renderer-budget telemetry patch.")
endif()
file(READ "${CMAKE_SOURCE_DIR}/runtime/src/vk/vk_device.cpp" _cs_fg_source)
if(NOT _cs_fg_source MATCHES "cs_ios_framegen_set_allocation_failed")
    message(FATAL_ERROR "Apply the verified native frame-generation allocation fallback patch.")
endif()
include("${CS_SUPPORT_DIR}/Runtime/PaintSplashIOS/CSIOSFrontend.cmake")
foreach(_source IN LISTS CS_IOS_FRONTEND_SOURCES)
    if(NOT IS_ABSOLUTE "${_source}" OR NOT EXISTS "${_source}" OR "${_source}" MATCHES "[Pp]rototype|\\.example|/desktop/(main|windows|menu|stage|setup|prepare|chooser)\\.cpp$|/android/jni_main\\.cpp$")
        message(FATAL_ERROR "Invalid or wrapper/example adapter source: ${_source}")
    endif()
endforeach()
foreach(_target IN LISTS CS_IOS_ADAPTER_TARGETS)
    if(NOT TARGET "${_target}")
        message(FATAL_ERROR "Missing iOS adapter target ${_target}.")
    endif()
endforeach()
find_program(GLSLC glslc REQUIRED NO_CMAKE_FIND_ROOT_PATH)
include(cmake/own_shaders.cmake)
file(GLOB CS_IOS_VK_SOURCES CONFIGURE_DEPENDS runtime/src/vk/*.cpp)
# Desktop replaces Android vsync with its platform refresh callback. The iOS
# CSPaintSplashDisplayClock provides that replacement; don't include both.
list(FILTER CS_IOS_VK_SOURCES EXCLUDE REGEX "/vk_vsync\\.cpp$")
set_source_files_properties(${GX2_SOURCES} ${CS_IOS_VK_SOURCES} PROPERTIES COMPILE_OPTIONS "-include;${CEMU_DIR}/cemu_shim.h")
target_link_libraries(cemu_latte PUBLIC ZLIB::ZLIB)
set(_cs_support "${CS_SUPPORT_DIR}/Runtime/PaintSplashIOS")
add_executable(paintsplash MACOSX_BUNDLE ${RUNTIME_SOURCES} ${GX2_SOURCES} ${CS_IOS_VK_SOURCES}
    runtime/src/audio_out_sdl.cpp runtime/src/audio_queue.cpp runtime/src/desktop/movie_decoder.cpp
    runtime/src/recomp/program.cpp runtime/src/recomp/decode.cpp runtime/src/recomp/cs_ios_static_loader.cpp
    "${CS_IOS_VOLK_SOURCE}" ${SPV_INCS} "${_cs_support}/CSIOSApp.mm" "${_cs_support}/CSIOSTitleVideoBridge.mm" "${_cs_support}/CSIOSNativeTitlePage.cpp" "${CS_SUPPORT_DIR}/Runtime/Mods/CSIOSContentMods.cpp" "${CS_SUPPORT_DIR}/Runtime/Mods/CSIOSModCompatibility.cpp" "${CS_SUPPORT_DIR}/Runtime/Mods/CSIOSModCatalog.cpp" ${CS_IOS_FRONTEND_SOURCES})
# Resource source is the private actual icon catalog, not an image placeholder.
if(NOT CS_IOS_PRIVATE_BINARY_LINK_ONLY)
    set_source_files_properties("${CS_IOS_ASSET_CATALOG}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources XCODE_EXPLICIT_FILE_TYPE folder.assetcatalog)
    target_sources(paintsplash PRIVATE "${CS_IOS_ASSET_CATALOG}")
    set_target_properties(paintsplash PROPERTIES XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
endif()
add_dependencies(paintsplash paintsplash_build_info)
set_target_properties(paintsplash PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CS_IOS_INFO_PLIST}"
    OBJCXX_STANDARD 20
    OBJCXX_STANDARD_REQUIRED TRUE
    XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES
    XCODE_ATTRIBUTE_ALWAYS_EMBED_SWIFT_STANDARD_LIBRARIES YES
    XCODE_ATTRIBUTE_SWIFT_INCLUDE_PATHS "${CS_IOS_APP_SWIFT_INCLUDE_PATHS}"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${CMAKE_XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER}"
    XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "$(inherited) /usr/lib/swift @executable_path/Frameworks"
    XCODE_ATTRIBUTE_LD_GENERATE_MAP_FILE YES
    XCODE_EMBED_FRAMEWORKS "${_cs_mvfw}"
    XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY YES
    XCODE_EMBED_FRAMEWORKS_REMOVE_HEADERS_ON_COPY YES)
if(CS_IOS_PRIVATE_BINARY_LINK_ONLY)
    set_target_properties(paintsplash PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
        XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY NO)
endif()
if(DEFINED CS_IOS_SWIFT_BRIDGING_HEADER)
    set_target_properties(paintsplash PROPERTIES XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "${CS_IOS_SWIFT_BRIDGING_HEADER}" XCODE_ATTRIBUTE_SWIFT_VERSION 5.0)
endif()
target_include_directories(paintsplash PRIVATE runtime/include runtime/src runtime/src/vk runtime/src/gx2
    "${_cs_support}" "${CS_IOS_FRONTEND_INCLUDE_DIRS}" "${CS_SUPPORT_DIR}/Runtime/Mods" "${CS_SUPPORT_DIR}/PaintSplashDisplay" "${CS_SUPPORT_DIR}/PaintSplashDisplay/iOS"
    "${CS_SUPPORT_DIR}/ControlsBridge" "${CS_SUPPORT_DIR}/ControlsNative" "${CS_SUPPORT_DIR}/Pointer" "${CS_SUPPORT_DIR}/Resolution"
    "${CS_SUPPORT_DIR}/Timing/PaintSplashAdaptation" "${CS_SUPPORT_DIR}/Timing/TitleMenuBridge" "${CMAKE_BINARY_DIR}/shaders"
    "${CS_IOS_VOLK_INCLUDE}" "${CS_IOS_VULKAN_INCLUDE}" "${CS_IOS_VMA_INCLUDE}" "${CS_IOS_GLSLANG_INCLUDE}" "${CS_IOS_ARCHIVE_INCLUDE}" "${CS_IOS_FFMPEG_INCLUDE}")
target_compile_definitions(paintsplash PRIVATE PAINTSPLASH_TARGET_IOS=1 PAINTSPLASH_IOS_NATIVE_INPUT=1 CS_NATIVE_TITLE_SETTINGS=1 CS_IOS_RENDER_TELEMETRY=1 PAINTSPLASH_FFMPEG=1 VK_USE_PLATFORM_METAL_EXT VK_NO_PROTOTYPES
    VMA_STATIC_VULKAN_FUNCTIONS=0 VMA_DYNAMIC_VULKAN_FUNCTIONS=1 VMA_VULKAN_VERSION=1001000)
target_compile_options(paintsplash PRIVATE $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:-ffp-contract=off>)
# Real iOS framework libraries. MoltenVK is embedded/signed, loaded by the
# verified native_window platform adapter, not a second naked dylib or static
# vk symbol provider competing with Volk. Audio/video use actual supplied game data.
foreach(_framework IN ITEMS UIKit Foundation QuartzCore Metal GameController AVFoundation AudioToolbox CoreHaptics UniformTypeIdentifiers)
    find_library(_cs_${_framework} ${_framework} REQUIRED)
    target_link_libraries(paintsplash PRIVATE "${_cs_${_framework}}")
endforeach()
target_link_libraries(paintsplash PRIVATE cemu_latte glslang glslang-default-resource-limits SPIRV SDL3::SDL3 archive_static ZLIB::ZLIB cs_ios_avcodec cs_ios_avutil ${CS_IOS_ADAPTER_TARGETS})
include("${CS_SUPPORT_DIR}/Runtime/cmake/CSAttachIOSAOT.cmake")
cs_attach_ios_aot(paintsplash "${CS_AOT_ARCHIVE}")
# The private input is never a Git/FetchContent dependency. Copy the user's
# exact extracted tree to the finished bundle BEFORE final signature/export.
# Packaging must recheck resource presence and normal signing after this step.
if(NOT CS_IOS_PRIVATE_BINARY_LINK_ONLY)
    add_custom_command(TARGET paintsplash POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CS_IOS_GAME_ROOT}" "$<TARGET_BUNDLE_DIR:paintsplash>/Game" VERBATIM)
    add_custom_command(TARGET paintsplash POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:paintsplash>/FixedPatches" VERBATIM)
endif()

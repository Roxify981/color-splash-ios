# Original build integration seam, not an upstream port or generator.
# Include at the *end* of construction of a real iOS executable. Generated
# game object archive must already exist from the same private title build.
function(cs_attach_ios_aot target archive)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Create the real iOS application target before attaching ahead-of-time game code.")
    endif()
    get_target_property(_attached "${target}" CS_IOS_AOT_ATTACHED)
    if(_attached)
        message(FATAL_ERROR "The native archive may be attached only once.")
    endif()
    get_target_property(_type "${target}" TYPE)
    get_target_property(_bundle "${target}" MACOSX_BUNDLE)
    if(NOT _type STREQUAL "EXECUTABLE" OR NOT _bundle)
        message(FATAL_ERROR "AOT code must be attached to the real iOS app executable bundle.")
    endif()
    string(TOLOWER "${CMAKE_OSX_SYSROOT}" _sdk)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" OR NOT _sdk MATCHES "iphoneos" OR NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64" OR NOT CMAKE_GENERATOR STREQUAL "Xcode")
        message(FATAL_ERROR "Configure an Xcode device target with CMAKE_SYSTEM_NAME=iOS, CMAKE_OSX_SYSROOT=iphoneos and CMAKE_OSX_ARCHITECTURES=arm64.")
    endif()
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS "15.0")
        message(FATAL_ERROR "Set an explicit supported iOS deployment minimum (15.0 or later).")
    endif()
    if(NOT IS_ABSOLUTE "${archive}" OR NOT EXISTS "${archive}" OR IS_DIRECTORY "${archive}" OR NOT archive MATCHES "\\.a$")
        message(FATAL_ERROR "Generate a private, actual iPhoneOS static archive first; no runtime compilation fallback is allowed.")
    endif()
    get_target_property(_sources "${target}" SOURCES)
    get_target_property(_libs "${target}" LINK_LIBRARIES)
    if("${_sources}" MATCHES "recomp/(loader|codegen|compile|build_code|emit|locals)\\.cpp" OR "${_libs}" MATCHES "LLVM|orcjit|jitlink")
        message(FATAL_ERROR "Incompatible on-device recompilation/JIT references still appear in this target. Replace runtime loader with static table adapter and remove LLVM from linked dependency closure.")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_checker "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_ios_archive.py")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${_checker}" "${archive}" --deployment "${CMAKE_OSX_DEPLOYMENT_TARGET}"
        RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
    if(NOT "${_rc}" STREQUAL "0")
        message(FATAL_ERROR "AOT archive metadata check failed: ${_err}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${archive}" "${_checker}")
    execute_process(COMMAND xcrun --sdk iphoneos nm -gU "${archive}"
        RESULT_VARIABLE _nmrc OUTPUT_VARIABLE _symbols ERROR_VARIABLE _nmerr)
    if(NOT "${_nmrc}" STREQUAL "0")
        message(FATAL_ERROR "Could not examine actual device archive symbols: ${_nmerr}")
    endif()
    # Seven external ABI roots, including the exact-title and exact-builtin
    # identity digests (the static loader checks both before guest writes).
    set(_cs_aot_roots g_recomp_funcs g_recomp_func_count g_recomp_imports g_recomp_import_count g_recomp_entry_point
        cs_aot_rpx_sha256 cs_aot_builtin_patch_sha256)
    foreach(_sym IN LISTS _cs_aot_roots)
        string(REGEX MATCHALL "[ \t]_${_sym}([\r\n]|$)" _defs "${_symbols}")
        list(LENGTH _defs _count)
        if(NOT _count EQUAL 1)
            message(FATAL_ERROR "Native archive must define exactly one ${_sym}; actual code and tables are required.")
        endif()
    endforeach()
    message(STATUS "${_out}")
    # The main runtime must actually reference the generated function tables,
    # and compile strong HLE callbacks directly into the executable. The static
    # adapter and platform glue must not attempt to load arbitrary native code.
    target_compile_definitions("${target}" PRIVATE PAINTSPLASH_STATIC_IOS_AOT=1)
    target_link_libraries("${target}" PRIVATE "${archive}")
    # Explicit archive-root extraction and dead-strip retention. RecompEntry
    # and RecompImport arrays retain ordinary native function symbols via
    # relocations. Do not also add -force_load or duplicate the archive: a
    # single link input plus unique -u roots is sufficient and avoids duplicate
    # symbol provenance. Darwin assembler names have the leading underscore.
    foreach(_sym IN LISTS _cs_aot_roots)
        target_link_options("${target}" PRIVATE "LINKER:-u,_${_sym}")
    endforeach()
    set_target_properties("${target}" PROPERTIES CS_IOS_AOT_ATTACHED TRUE)
    # Repeat metadata validation if an archive changes after configure.
    add_custom_command(TARGET "${target}" PRE_LINK
        COMMAND "${Python3_EXECUTABLE}" "${_checker}" "${archive}" --deployment "${CMAKE_OSX_DEPLOYMENT_TARGET}"
        VERBATIM)
endfunction()

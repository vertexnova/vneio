#==============================================================================
# Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   January 2026
#
# Autodoc:   yes
#==============================================================================

# VneIo - mesh, image and volume I/O (VertexNova core).
#
# File map (top to bottom):
#   1. Project, version, top-level detection
#   2. Paths and CMake module path
#   3. Library kind (static vs shared), options, platform
#   4. Compile interface (warnings) and helpers
#   5. Internal deps: vnecommon + vnelogging (only when no parent provides them)
#   6. External deps: Assimp, stb_image, NrrdIO, zlib
#   7. Libraries: vneio_mesh, vneio_image, vneio_asset_io, aggregate vneio
#   8. Tests and examples
#   9. Install and package config (find_package(VneIo))
#
# Used as a subproject by vnerhi (cmake/VneRhiDeps.cmake) and vnegfx (cmake/VneGfxDeps.cmake). Keep the
# VNEIO_* cache options, the vne::io* aliases and the raw target names (vneio_mesh, vneio_image, stb_image,
# NrrdIO, assimp, zlibstatic) stable: those projects set and touch them.

cmake_minimum_required(VERSION 3.16)

# A second add_subdirectory of vneio in the same build (e.g. vnerhi, then vnegfx) reuses the first one.
if(TARGET vne::io)
    message(STATUS "VneIo: already configured in this build; reusing existing vne::io targets")
    return()
endif()

file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" _vneio_version)
string(STRIP "${_vneio_version}" _vneio_version)
project(vneio VERSION ${_vneio_version} LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(_VNEIO_IS_TOP_LEVEL TRUE)
else()
    set(_VNEIO_IS_TOP_LEVEL FALSE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(_VNEIO_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

# =============================================================================
# Paths and CMake module path
# =============================================================================

set(VNEIO_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(VNEIO_INCLUDE_DIR ${VNEIO_ROOT}/include)
set(VNEIO_SRC_DIR ${VNEIO_ROOT}/src)
set(VNEIO_EXTERNAL_DIR ${VNEIO_ROOT}/deps/external)
set(VNEIO_TESTDATA_DIR "${VNEIO_ROOT}/testdata")
set(VNEIO_TEST_OUTPUT_DIR "${PROJECT_BINARY_DIR}/test_output")
set(VNEIO_GENERATED_INCLUDE_DIR "${PROJECT_BINARY_DIR}/include")

if(EXISTS "${VNEIO_ROOT}/cmake/vnecmake/modules")
    list(APPEND CMAKE_MODULE_PATH "${VNEIO_ROOT}/cmake/vnecmake/modules")
endif()
list(APPEND CMAKE_MODULE_PATH "${VNEIO_ROOT}/cmake")

# Optional configure-time git submodule update (top-level only). Off by default so add_subdirectory /
# FetchContent consumers are not hit with git side effects.
option(VNEIO_UPDATE_SUBMODULES "Top-level VneIo: run git submodule update at configure time" OFF)
if(VNEIO_UPDATE_SUBMODULES AND _VNEIO_IS_TOP_LEVEL AND EXISTS "${VNEIO_ROOT}/cmake/GitSubmodule.cmake")
    include(GitSubmodule)
endif()

# =============================================================================
# Library type - one of static or shared for all VneIo component libraries
# =============================================================================
# Typical layout: cmake -B build/<static|shared>/<Release|Debug>

set(VNEIO_LIB_TYPE "static" CACHE STRING "Library type for VneIo component libs: static or shared (one per build)")
set_property(CACHE VNEIO_LIB_TYPE PROPERTY STRINGS static shared)
if(NOT VNEIO_LIB_TYPE STREQUAL "static" AND NOT VNEIO_LIB_TYPE STREQUAL "shared")
    message(FATAL_ERROR "VNEIO_LIB_TYPE must be 'static' or 'shared'. Got: ${VNEIO_LIB_TYPE}")
endif()
if(VNEIO_LIB_TYPE STREQUAL "shared")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(_VNEIO_LIB_KIND SHARED)
else()
    set(_VNEIO_LIB_KIND STATIC)
endif()
message(STATUS "VneIo ${PROJECT_VERSION}: VNEIO_LIB_TYPE=${VNEIO_LIB_TYPE}")

# =============================================================================
# Options
# =============================================================================

option(VNEIO_DEV "Dev build: tests + examples ON for local development" ${_VNEIO_IS_TOP_LEVEL})
option(VNEIO_CI "CI/release-style build: examples OFF" OFF)
option(VNEIO_BUILD_TESTS "Build VneIo tests" OFF)
option(VNEIO_BUILD_EXAMPLES "Build VneIo headless examples (ON when VNEIO_DEV=ON)" OFF)
# Local development builds (top-level, VNEIO_DEV=ON, not CI) build everything, so an IDE such as Qt Creator shows the
# video and USD examples and tests from the first configure. These are defaults only: a value already in the cache,
# or given with -D, is kept, and either can still be switched off. Consumers (vneio as a subproject) and CI keep
# them opt-in.
set(_vneio_dev_default OFF)
if(VNEIO_DEV AND NOT VNEIO_CI)
    set(_vneio_dev_default ON)
endif()
option(VNEIO_BUILD_MESH "Build mesh component (Assimp)" ON)
# tinyusdz is FetchContent-cloned at a pinned tag and patched at configure time, so this needs network
# access on first configure and adds noticeably to build time.
option(VNEIO_BUILD_USD "Enable USD import (.usd/.usda/.usdc/.usdz) via Assimp + tinyusdz (ON in dev builds)"
       ${_vneio_dev_default})
option(VNEIO_BUILD_IMAGE "Build image and volume component" ON)
option(VNEIO_BUILD_VIDEO
       "Build video component (files and camera); ON in dev builds, where a missing backend falls back to null"
       ${_vneio_dev_default})
set(VNEIO_VIDEO_BACKEND "auto" CACHE STRING "Video backend: auto, ffmpeg, avfoundation, web or null")
set_property(CACHE VNEIO_VIDEO_BACKEND PROPERTY STRINGS auto ffmpeg avfoundation web null)
option(VNEIO_BUILD_FONT "Build font component (msdf-atlas-gen loader, TTF SDF atlas generator); needs the image component" ON)
option(VNEIO_SKIP_INSTALL "Do not generate install rules for VneIo (and the internal deps it adds)" OFF)
option(ENABLE_COVERAGE "Top-level VneIo: code coverage (gcov/lcov)" OFF)
option(ENABLE_ASAN "Top-level VneIo: AddressSanitizer + UndefinedBehaviorSanitizer (Clang/GCC, not Windows)" OFF)
option(ENABLE_TSAN "Top-level VneIo: ThreadSanitizer (Clang/GCC, not Windows; cannot be combined with ASan)" OFF)
option(VNEIO_BUILD_DOCS "Top-level VneIo: add the vneio_doc_doxygen target (API docs from docs/doxyfile.in)" OFF)

if(VNEIO_CI)
    set(VNEIO_DEV OFF CACHE BOOL "" FORCE)
    set(VNEIO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    message(STATUS "VneIo: CI/release-style (VNEIO_CI=ON) -> VNEIO_BUILD_EXAMPLES=OFF")
elseif(VNEIO_DEV)
    set(VNEIO_BUILD_TESTS ON CACHE BOOL "" FORCE)
    set(VNEIO_BUILD_EXAMPLES ON CACHE BOOL "" FORCE)
    message(STATUS "VneIo: DEV (VNEIO_DEV=ON) -> VNEIO_BUILD_TESTS=ON, VNEIO_BUILD_EXAMPLES=ON")
endif()

# iOS + Xcode under CI: skip code signing for static libs (no signing identity on runners).
if(VNEIO_CI AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
    set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO)
endif()

# Coverage and sanitizers change global flags, so they only apply when VneIo is the top-level project.
if(_VNEIO_IS_TOP_LEVEL)
    if(ENABLE_COVERAGE AND ENABLE_ASAN)
        message(FATAL_ERROR "ENABLE_COVERAGE and ENABLE_ASAN cannot both be ON.")
    endif()
    if(ENABLE_TSAN AND (ENABLE_ASAN OR ENABLE_COVERAGE))
        message(FATAL_ERROR "ENABLE_TSAN cannot be combined with ENABLE_ASAN or ENABLE_COVERAGE.")
    endif()
    include(FindCoverage OPTIONAL)
    if(ENABLE_COVERAGE)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            # Only vneio's own components are instrumented (see vneio_configure_component): third-party code
            # (stb, NrrdIO, Assimp) is not reported, and optimised, multi-threaded decoders such as stb_image
            # produced negative gcov counts that make lcov 2.x fail the capture. Atomic updates keep the counts
            # of vneio's own code exact while tests decode on several threads.
            # vnecmake's FindCoverage appends coverage flags to the global CMAKE_CXX_FLAGS, which instruments every
            # dependency too (and its -O0 loses to the build type's -O2/-O3). Take them back out of this directory
            # scope; vneio's components get their own flags, with -O0 placed after the build type's level.
            foreach(_vneio_cov_flag IN ITEMS --coverage -O0 -fprofile-arcs -ftest-coverage)
                string(REPLACE " ${_vneio_cov_flag}" "" CMAKE_CXX_FLAGS " ${CMAKE_CXX_FLAGS}")
                string(STRIP "${CMAKE_CXX_FLAGS}" CMAKE_CXX_FLAGS)
            endforeach()
            string(REPLACE "--coverage" "" CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS}")
            set(VNEIO_COVERAGE_COMPILE_OPTIONS --coverage -O0 -fprofile-update=atomic)
            add_link_options(--coverage)
        endif()
        set(VNEIO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        message(STATUS "VneIo: ENABLE_COVERAGE=ON -> VNEIO_BUILD_EXAMPLES=OFF")
    endif()
    if(ENABLE_ASAN)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT WIN32)
            add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
            add_link_options(-fsanitize=address,undefined)
        else()
            message(WARNING "ENABLE_ASAN is only supported with GCC/Clang on Linux/macOS - ignoring.")
        endif()
    endif()
    if(ENABLE_TSAN)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT WIN32)
            add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
            add_link_options(-fsanitize=thread)
        else()
            message(WARNING "ENABLE_TSAN is only supported with GCC/Clang on Linux/macOS - ignoring.")
        endif()
    endif()
endif()

# =============================================================================
# Platform (VNE_TARGET_PLATFORM) - shared with the VertexNova deps
# =============================================================================
if(NOT DEFINED VNE_TARGET_PLATFORM)
    if(EMSCRIPTEN)
        set(VNE_TARGET_PLATFORM "Web")
    elseif(WIN32)
        set(VNE_TARGET_PLATFORM "Windows")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "visionOS")
        set(VNE_TARGET_PLATFORM "visionOS")
    elseif(IOS OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(VNE_TARGET_PLATFORM "iOS")
    elseif(APPLE)
        set(VNE_TARGET_PLATFORM "macOS")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
        set(VNE_TARGET_PLATFORM "Android")
    elseif(UNIX)
        set(VNE_TARGET_PLATFORM "Linux")
    else()
        set(VNE_TARGET_PLATFORM "Unknown")
    endif()
endif()
message(STATUS "VneIo: platform ${VNE_TARGET_PLATFORM}")

# =============================================================================
# Compile interface and helpers
# =============================================================================

# API docs: scripts/tools/generate-docs.sh configures with -DVNEIO_BUILD_DOCS=ON and builds vneio_doc_doxygen.
# Own option and target name: the vnecmake Doxygen module keys on ENABLE_DOXYGEN, which the embedded
# vnelogging reads too, so both would define doc_doxygen.
if(VNEIO_BUILD_DOCS AND _VNEIO_IS_TOP_LEVEL)
    find_package(Doxygen REQUIRED)
    if(DOXYGEN_DOT_FOUND)
        set(DOXYGEN_HAVE_DOT YES)
    else()
        set(DOXYGEN_HAVE_DOT NO)
    endif()
    configure_file("${VNEIO_ROOT}/docs/doxyfile.in" "${CMAKE_CURRENT_BINARY_DIR}/vneio_doxyfile" @ONLY)
    add_custom_target(vneio_doc_doxygen
        COMMAND ${DOXYGEN_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/vneio_doxyfile"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Generating VneIo API documentation with Doxygen"
        VERBATIM)
endif()

# Warnings apply to VneIo's own sources only; consumers never inherit them (linked as BUILD_INTERFACE PRIVATE).
add_library(VneIoWarnings INTERFACE)
if(EXISTS "${VNEIO_ROOT}/cmake/vnecmake/modules/ProjectWarnings.cmake")
    include(ProjectWarnings)
    set_project_warnings(VneIoWarnings)
else()
    target_compile_options(VneIoWarnings INTERFACE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
    )
endif()
add_library(vne::io::Warnings ALIAS VneIoWarnings)

# Third-party targets built in-tree: never use VneIo's strict warnings.
function(vneio_target_suppress_external_warnings target_name)
    if(NOT TARGET "${target_name}")
        return()
    endif()
    get_target_property(_imported "${target_name}" IMPORTED)
    get_target_property(_type "${target_name}" TYPE)
    if(_imported OR _type STREQUAL "INTERFACE_LIBRARY")
        return()
    endif()
    if(MSVC)
        target_compile_options("${target_name}" PRIVATE /W0)
    else()
        target_compile_options("${target_name}" PRIVATE $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:-w>)
    endif()
endfunction()

# Common setup for every VneIo component library.
#   vneio_configure_component(<target> <export-name>)
function(vneio_configure_component target_name export_name)
    target_compile_features(${target_name} PUBLIC cxx_std_20)
    target_include_directories(${target_name}
        PUBLIC
            $<BUILD_INTERFACE:${VNEIO_INCLUDE_DIR}>
            $<BUILD_INTERFACE:${VNEIO_GENERATED_INCLUDE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE
            ${VNEIO_SRC_DIR}
    )
    # Copy the warning flags instead of linking VneIoWarnings, so nothing about them reaches the export.
    target_compile_options(${target_name} PRIVATE $<TARGET_PROPERTY:VneIoWarnings,INTERFACE_COMPILE_OPTIONS>)
    if(VNEIO_COVERAGE_COMPILE_OPTIONS)
        target_compile_options(${target_name} PRIVATE ${VNEIO_COVERAGE_COMPILE_OPTIONS})
    endif()
    target_link_libraries(${target_name} PRIVATE vne::logging)
    set_target_properties(${target_name} PROPERTIES EXPORT_NAME ${export_name})
    if(_VNEIO_LIB_KIND STREQUAL "SHARED")
        target_compile_definitions(${target_name} PRIVATE VNEIO_BUILDING_DLL INTERFACE VNEIO_DLL)
        set_target_properties(${target_name} PROPERTIES
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
        )
        if(MSVC)
            target_compile_options(${target_name} PRIVATE /wd4251 /wd4275)
        else()
            set_target_properties(${target_name} PROPERTIES
                CXX_VISIBILITY_PRESET hidden
                VISIBILITY_INLINES_HIDDEN ON
            )
            # Installed libraries find their siblings (the other vneio libraries and libvnelogging) in their own
            # directory. Without this the install step empties the runtime path, and on Linux a library's
            # dependencies are searched with that library's RUNPATH, not the executable's.
            if(APPLE)
                set_target_properties(${target_name} PROPERTIES INSTALL_RPATH "@loader_path")
            else()
                set_target_properties(${target_name} PROPERTIES INSTALL_RPATH "$ORIGIN")
            endif()
        endif()
    endif()
    if(MSVC)
        target_compile_definitions(${target_name} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endfunction()

include(GNUInstallDirs)

# Public, installed version header (vertexnova/io/version.h).
configure_file("${VNEIO_ROOT}/cmake/version.h.in" "${VNEIO_GENERATED_INCLUDE_DIR}/vertexnova/io/version.h" @ONLY)

# =============================================================================
# Internal deps: vnecommon + vnelogging (deps/internal), added only when no parent provides them
# =============================================================================
if(NOT VNEIO_DEPS_INTERNAL_DIR)
    set(VNEIO_DEPS_INTERNAL_DIR ${VNEIO_ROOT}/deps/internal)
endif()

# Variables set here are scoped to the function, so the subprojects' options see them (CMP0077) without
# VneIo writing global names such as BUILD_TESTS / BUILD_EXAMPLES into the cache.
function(_vneio_add_internal_deps)
    set(BUILD_TESTS OFF)
    set(BUILD_EXAMPLES OFF)
    set(VNE_COMMON_SKIP_INSTALL ${VNEIO_SKIP_INSTALL})
    set(VNE_LOGGING_SKIP_INSTALL ${VNEIO_SKIP_INSTALL})
    set(VNE_LOGGING_TESTS OFF)
    set(VNE_LOGGING_DEV OFF)
    if(NOT TARGET vne::common AND EXISTS "${VNEIO_DEPS_INTERNAL_DIR}/vnecommon/CMakeLists.txt")
        add_subdirectory("${VNEIO_DEPS_INTERNAL_DIR}/vnecommon" "${PROJECT_BINARY_DIR}/deps/internal/vnecommon")
    endif()
    if(NOT TARGET vne::logging AND EXISTS "${VNEIO_DEPS_INTERNAL_DIR}/vnelogging/CMakeLists.txt")
        # vnelogging asks parents to align its library type through the cache (see its CMakeLists.txt).
        set(VNE_LOGGING_LIB_TYPE "${VNEIO_LIB_TYPE}" CACHE STRING "" FORCE)
        add_subdirectory("${VNEIO_DEPS_INTERNAL_DIR}/vnelogging" "${PROJECT_BINARY_DIR}/deps/internal/vnelogging")
        message(STATUS "VneIo: using vnelogging from ${VNEIO_DEPS_INTERNAL_DIR}/vnelogging")
    endif()
endfunction()

if(TARGET vne::logging)
    message(STATUS "VneIo: using vne::logging from parent")
else()
    _vneio_add_internal_deps()
endif()
if(NOT TARGET vne::logging)
    message(FATAL_ERROR
        "VneIo needs vne::logging. Init deps/internal/vnelogging (git submodule update --init --recursive) "
        "or add vnelogging before VneIo.")
endif()
find_package(Threads REQUIRED)

# =============================================================================
# External: Assimp (mesh) - parent target, deps/external/assimp, then find_package
# =============================================================================
# In-tree Assimp is always a static library: a shared VneIo embeds it in libvneio_mesh, so there is no extra
# shared library to ship. It is installed (assimp::assimp) only for static VneIo, whose consumers link it.
function(_vneio_add_assimp)
    set(BUILD_SHARED_LIBS OFF)
    set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
    # Minimal Assimp: OBJ, STL, PLY, glTF (+ USD on request); no exporters (VneIo has its own OBJ exporter).
    set(ASSIMP_NO_EXPORT ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_OBJ_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_STL_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_PLY_IMPORTER ON CACHE BOOL "" FORCE)
    set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)
    # Always written, so turning VNEIO_BUILD_USD off on reconfigure disables the importer again.
    set(ASSIMP_BUILD_USD_IMPORTER ${VNEIO_BUILD_USD} CACHE BOOL "" FORCE)
    # Static VneIo consumers link assimp::assimp, so Assimp installs its library and package config; its
    # install rules only run when the directory is not EXCLUDE_FROM_ALL.
    if(VNEIO_LIB_TYPE STREQUAL "static" AND NOT VNEIO_SKIP_INSTALL)
        set(ASSIMP_INSTALL ON CACHE BOOL "" FORCE)
        add_subdirectory("${VNEIO_EXTERNAL_DIR}/assimp" "${PROJECT_BINARY_DIR}/deps/external/assimp")
    else()
        set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
        add_subdirectory("${VNEIO_EXTERNAL_DIR}/assimp" "${PROJECT_BINARY_DIR}/deps/external/assimp" EXCLUDE_FROM_ALL)
    endif()
    # The tinyusdz headers Assimp fetches use uint32_t / uint8_t without including <cstdint>; newer libstdc++
    # (GCC 15) no longer provides it indirectly. Force it for C++ only; the same sources are compiled as C too.
    if(VNEIO_BUILD_USD AND TARGET assimp AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(assimp PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include cstdint>")
    endif()
endfunction()

set(VNEIO_ASSIMP_TARGET "")
if(VNEIO_BUILD_MESH)
    if(TARGET assimp::assimp)
        set(VNEIO_ASSIMP_TARGET assimp::assimp)
        message(STATUS "VneIo: using assimp::assimp from parent")
    elseif(TARGET assimp)
        set(VNEIO_ASSIMP_TARGET assimp)
        message(STATUS "VneIo: using assimp from parent")
    elseif(EXISTS "${VNEIO_EXTERNAL_DIR}/assimp/CMakeLists.txt")
        _vneio_add_assimp()
        set(VNEIO_ASSIMP_TARGET assimp)
        vneio_target_suppress_external_warnings(assimp)
        message(STATUS "VneIo: using Assimp from deps/external/assimp (static)")
    else()
        find_package(assimp QUIET)
        if(assimp_FOUND)
            set(VNEIO_ASSIMP_TARGET assimp::assimp)
            message(STATUS "VneIo: using Assimp from find_package")
        else()
            message(WARNING "VneIo: Assimp not found; the mesh component is disabled. "
                            "Init deps/external/assimp or set assimp_DIR.")
        endif()
    endif()
endif()

# Assimp's bundled zlib (zlibstatic) uses directory-scope includes; record them for NrrdIO / vneio_image.
set(_vneio_assimp_zlib_includes "")
if(TARGET zlibstatic AND EXISTS "${VNEIO_EXTERNAL_DIR}/assimp/contrib/zlib")
    set(_vneio_assimp_zlib_includes
        "${VNEIO_EXTERNAL_DIR}/assimp/contrib/zlib"
        "${PROJECT_BINARY_DIR}/deps/external/assimp/contrib/zlib"
    )
endif()

# =============================================================================
# External: zlib (image) - system ZLIB, then Assimp's zlibstatic, then the Emscripten port
# =============================================================================
# Selects which compression implementation is compiled: compression_zlib.cpp or compression_none.cpp.
set(_vneio_zlib_target "")
set(_vneio_zlib_emscripten_port FALSE)
if(VNEIO_BUILD_IMAGE)
    if(NOT TARGET ZLIB::ZLIB)
        find_package(ZLIB QUIET)
    endif()
    if(TARGET ZLIB::ZLIB)
        set(_vneio_zlib_target ZLIB::ZLIB)
    elseif(TARGET zlibstatic)
        add_library(ZLIB::ZLIB ALIAS zlibstatic)
        set(ZLIB_FOUND TRUE)
        set(_vneio_zlib_target zlibstatic)
        message(STATUS "VneIo: using Assimp zlibstatic for compression")
    elseif(EMSCRIPTEN)
        set(_vneio_zlib_emscripten_port TRUE)
        message(STATUS "VneIo: using the Emscripten zlib port (-sUSE_ZLIB=1)")
    else()
        message(STATUS "VneIo: zlib not found; gzip/zlib volumes are unsupported in this build")
    endif()
    # NrrdIO links ZLIB::ZLIB itself; without that target (no zlib, or the Emscripten port) it must not try.
    if(NOT TARGET ZLIB::ZLIB)
        set(NRRDIO_USE_ZLIB OFF CACHE BOOL "Disable ZLIB in NrrdIO when ZLIB::ZLIB is not available" FORCE)
    endif()
endif()

# =============================================================================
# External: stb_image and NrrdIO (image) - in-tree, merged into vneio_image
# =============================================================================
set(VNEIO_STB_TARGET "")
set(VNEIO_NRRDIO_TARGET "")
if(VNEIO_BUILD_IMAGE)
    if(NOT EXISTS "${VNEIO_EXTERNAL_DIR}/stb_image/CMakeLists.txt")
        message(FATAL_ERROR "VneIo: deps/external/stb_image is missing (it is committed in the repository).")
    endif()
    set(STB_IMAGE_OBJECT_LIBRARY ON CACHE BOOL "Embed stb into vneio_image (VneIo)" FORCE)
    add_subdirectory("${VNEIO_EXTERNAL_DIR}/stb_image" "${PROJECT_BINARY_DIR}/deps/external/stb_image")
    # Decode only what the documentation promises (PNG, JPG, BMP, TGA, HDR); every extra format is attack surface.
    # Image sides are capped so a small header cannot ask for a huge allocation.
    target_compile_definitions(stb_image PRIVATE STBI_NO_GIF STBI_NO_PSD STBI_NO_PIC STBI_NO_PNM
                               STBI_MAX_DIMENSIONS=16384)
    set(VNEIO_STB_TARGET stb_image)
    vneio_target_suppress_external_warnings(stb_image)

    if(DEFINED BUILD_SHARED_LIBS)
        set(_vneio_saved_bsl ${BUILD_SHARED_LIBS})
    endif()
    set(BUILD_SHARED_LIBS OFF)
    if(TARGET NrrdIO)
        set(VNEIO_NRRDIO_TARGET NrrdIO)
        message(STATUS "VneIo: using NrrdIO from parent")
    elseif(EXISTS "${VNEIO_EXTERNAL_DIR}/nrrdio/nrrdio/CMakeLists.txt")
        add_subdirectory("${VNEIO_EXTERNAL_DIR}/nrrdio/nrrdio" "${PROJECT_BINARY_DIR}/deps/external/nrrdio" EXCLUDE_FROM_ALL)
        set(VNEIO_NRRDIO_TARGET NrrdIO)
    elseif(EXISTS "${VNEIO_EXTERNAL_DIR}/nrrdio/CMakeLists.txt")
        add_subdirectory("${VNEIO_EXTERNAL_DIR}/nrrdio" "${PROJECT_BINARY_DIR}/deps/external/nrrdio" EXCLUDE_FROM_ALL)
        set(VNEIO_NRRDIO_TARGET NrrdIO)
    else()
        find_package(nrrdio QUIET)
        if(nrrdio_FOUND)
            set(VNEIO_NRRDIO_TARGET nrrdio::nrrdio)
        endif()
    endif()
    if(DEFINED _vneio_saved_bsl)
        set(BUILD_SHARED_LIBS ${_vneio_saved_bsl})
    else()
        unset(BUILD_SHARED_LIBS)
    endif()
    if(NOT VNEIO_NRRDIO_TARGET)
        message(FATAL_ERROR "VneIo: NrrdIO is required for the image component. "
                            "Init deps/external/nrrdio or set nrrdio_DIR.")
    endif()
    if(TARGET NrrdIO)
        set_target_properties(NrrdIO PROPERTIES POSITION_INDEPENDENT_CODE ON)
        vneio_target_suppress_external_warnings(NrrdIO)
        if(_vneio_assimp_zlib_includes)
            target_include_directories(NrrdIO PRIVATE ${_vneio_assimp_zlib_includes})
        endif()
        if(WIN32)
            target_compile_definitions(NrrdIO PRIVATE TEEM_STATIC)
        endif()
    endif()
endif()

# Links an in-tree dependency: OBJECT libraries are merged into the component, others are linked.
function(_vneio_link_or_merge target_name dep)
    get_target_property(_imported ${dep} IMPORTED)
    get_target_property(_type ${dep} TYPE)
    if(NOT _imported AND _type STREQUAL "OBJECT_LIBRARY")
        target_sources(${target_name} PRIVATE $<TARGET_OBJECTS:${dep}>)
        add_dependencies(${target_name} ${dep})
    else()
        target_link_libraries(${target_name} PRIVATE ${dep})
    endif()
endfunction()

# =============================================================================
# Target: vneio_mesh
# =============================================================================
if(VNEIO_BUILD_MESH AND VNEIO_ASSIMP_TARGET)
    add_library(vneio_mesh ${_VNEIO_LIB_KIND}
        src/vertexnova/io/mesh/assimp_loader.cpp
        src/vertexnova/io/mesh/assimp_reader.cpp
        src/vertexnova/io/mesh/mesh_exporter_obj.cpp
        src/vertexnova/io/mesh/mesh_utils.cpp
    )
    vneio_configure_component(vneio_mesh io::mesh)
    target_link_libraries(vneio_mesh PRIVATE ${VNEIO_ASSIMP_TARGET})
    add_library(vne::io::mesh ALIAS vneio_mesh)
endif()

# =============================================================================
# Target: vneio_image
# =============================================================================
if(VNEIO_BUILD_IMAGE)
    set(_vneio_image_sources
        src/vertexnova/io/image/image.cpp
        src/vertexnova/io/volume/nrrd_loader.cpp
        src/vertexnova/io/volume/nrrd_reader.cpp
        src/vertexnova/io/volume/mhd_loader.cpp
        src/vertexnova/io/volume/mhd_reader.cpp
        src/vertexnova/io/image/stb_image_loader.cpp
        src/vertexnova/io/volume/tar_slice_volume_loader.cpp
        src/vertexnova/io/volume/tar_slice_volume_reader.cpp
        src/vertexnova/io/volume/gzip_flat_volume_loader.cpp
        src/vertexnova/io/volume/gzip_flat_volume_reader.cpp
        src/vertexnova/io/volume/volume_format.cpp
        src/vertexnova/io/volume/volume_dispatcher.cpp
        src/vertexnova/io/volume/volume_file_loader.cpp
        src/vertexnova/io/volume/volume_utils.cpp
        src/vertexnova/io/volume/volume_exporter_nrrd.cpp
        src/vertexnova/io/volume/volume_exporter_mhd.cpp
    )
    # Exactly one compression implementation, chosen by whether zlib is available.
    if(_vneio_zlib_target OR _vneio_zlib_emscripten_port)
        list(APPEND _vneio_image_sources src/vertexnova/io/common/compression_zlib.cpp)
    else()
        list(APPEND _vneio_image_sources src/vertexnova/io/common/compression_none.cpp)
    endif()
    add_library(vneio_image ${_VNEIO_LIB_KIND} ${_vneio_image_sources})
    vneio_configure_component(vneio_image io::image)
    target_include_directories(vneio_image PRIVATE "${VNEIO_EXTERNAL_DIR}/stb_image/src")
    _vneio_link_or_merge(vneio_image ${VNEIO_STB_TARGET})
    _vneio_link_or_merge(vneio_image ${VNEIO_NRRDIO_TARGET})
    if(TARGET NrrdIO)
        get_target_property(_vneio_nrrd_src NrrdIO SOURCE_DIR)
        target_include_directories(vneio_image PRIVATE "${_vneio_nrrd_src}")
    endif()
    if(_vneio_zlib_target)
        target_link_libraries(vneio_image PRIVATE ${_vneio_zlib_target})
        if(_vneio_assimp_zlib_includes)
            target_include_directories(vneio_image PRIVATE ${_vneio_assimp_zlib_includes})
        endif()
    elseif(_vneio_zlib_emscripten_port)
        target_compile_options(vneio_image PRIVATE "SHELL:-sUSE_ZLIB=1")
        target_link_options(vneio_image INTERFACE "SHELL:-sUSE_ZLIB=1")
    endif()
    if(WIN32 AND TARGET NrrdIO)
        target_compile_definitions(vneio_image PRIVATE TEEM_STATIC)
    endif()
    add_library(vne::io::image ALIAS vneio_image)
endif()

# =============================================================================
# Target: vneio_font (needs the image component for the atlas PNG)
# =============================================================================
if(VNEIO_BUILD_FONT AND TARGET vneio_image)
    add_library(vneio_font ${_VNEIO_LIB_KIND}
        src/vertexnova/io/font/font_atlas.cpp
        src/vertexnova/io/font/msdf_atlas_loader.cpp
        src/vertexnova/io/font/sdf_atlas_generator.cpp
    )
    vneio_configure_component(vneio_font io::font)
    target_link_libraries(vneio_font PUBLIC vneio_image)
    # stb_truetype and RapidJSON are third-party: system include paths keep their warnings out of the build.
    target_include_directories(vneio_font SYSTEM PRIVATE "${VNEIO_EXTERNAL_DIR}/stb_truetype" "${VNEIO_EXTERNAL_DIR}/rapidjson/include")
    add_library(vne::io::font ALIAS vneio_font)
endif()

# =============================================================================
# Target: vneio_video (opt-in). Exactly one backend is compiled, chosen here, never by #if in sources:
#   avfoundation  Apple platforms (default there)       web  Emscripten (default there)
#   ffmpeg        everywhere else when FFmpeg is found   null  fails every open
# =============================================================================
if(VNEIO_BUILD_VIDEO)
    set(_vneio_apple FALSE)
    if(VNE_TARGET_PLATFORM STREQUAL "macOS" OR VNE_TARGET_PLATFORM STREQUAL "iOS" OR VNE_TARGET_PLATFORM STREQUAL "visionOS")
        set(_vneio_apple TRUE)
    endif()
    set(_vneio_video_backend "${VNEIO_VIDEO_BACKEND}")
    if(_vneio_video_backend STREQUAL "ffmpeg" OR _vneio_video_backend STREQUAL "auto")
        # FFmpeg is only searched when it can be used.
        if(NOT EMSCRIPTEN AND NOT (_vneio_apple AND _vneio_video_backend STREQUAL "auto"))
            include(VneIoFFmpeg)
        endif()
    endif()
    if(_vneio_video_backend STREQUAL "auto")
        if(EMSCRIPTEN)
            set(_vneio_video_backend web)
        elseif(_vneio_apple)
            set(_vneio_video_backend avfoundation)
        elseif(VNEIO_FFMPEG_FOUND)
            set(_vneio_video_backend ffmpeg)
        else()
            set(_vneio_video_backend null)
            message(STATUS "VneIo video: FFmpeg not found; the video component will use the null backend")
        endif()
    endif()
    if(_vneio_video_backend STREQUAL "ffmpeg" AND NOT VNEIO_FFMPEG_FOUND)
        message(FATAL_ERROR "VNEIO_VIDEO_BACKEND=ffmpeg but FFmpeg was not found (set FFMPEG_ROOT).")
    endif()
    if(_vneio_video_backend STREQUAL "avfoundation" AND NOT _vneio_apple)
        message(FATAL_ERROR "VNEIO_VIDEO_BACKEND=avfoundation needs an Apple platform.")
    endif()
    if(_vneio_video_backend STREQUAL "web" AND NOT EMSCRIPTEN)
        message(FATAL_ERROR "VNEIO_VIDEO_BACKEND=web needs Emscripten.")
    endif()
    if(NOT _vneio_video_backend MATCHES "^(ffmpeg|avfoundation|web|null)$")
        message(FATAL_ERROR "VNEIO_VIDEO_BACKEND must be auto, ffmpeg, avfoundation, web or null. Got: ${VNEIO_VIDEO_BACKEND}")
    endif()
    message(STATUS "VneIo video: backend ${_vneio_video_backend}")
    set(VNEIO_VIDEO_BACKEND_SELECTED "${_vneio_video_backend}" CACHE INTERNAL "Video backend compiled into vneio_video")

    # null_video_source.cpp is always built; exactly one backend file defines createVideoSource().
    set(_vneio_video_backend_file_ffmpeg ffmpeg_video_source.cpp)
    set(_vneio_video_backend_file_avfoundation avfoundation_video_source.mm)
    set(_vneio_video_backend_file_web web_video_source.cpp)
    set(_vneio_video_backend_file_null null_video_backend.cpp)
    set(_vneio_video_sources
        src/vertexnova/io/video/null_video_source.cpp
        src/vertexnova/io/video/${_vneio_video_backend_file_${_vneio_video_backend}})
    if(_vneio_video_backend STREQUAL "avfoundation")
        enable_language(OBJCXX)
    endif()
    if(_vneio_video_backend STREQUAL "ffmpeg")
        # Cameras go through a libavdevice input, one file per platform; without libavdevice there are none.
        set(_vneio_camera_file ffmpeg_camera_none.cpp)
        if(VNEIO_FFMPEG_HAS_AVDEVICE)
            if(WIN32)
                set(_vneio_camera_file ffmpeg_camera_dshow.cpp)
            elseif(_vneio_apple)
                set(_vneio_camera_file ffmpeg_camera_avfoundation.cpp)
            elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                set(_vneio_camera_file ffmpeg_camera_v4l2.cpp)
            endif()
        endif()
        message(STATUS "VneIo video: FFmpeg cameras via ${_vneio_camera_file}")
        list(APPEND _vneio_video_sources src/vertexnova/io/video/${_vneio_camera_file})
    endif()

    add_library(vneio_video ${_VNEIO_LIB_KIND} ${_vneio_video_sources})
    vneio_configure_component(vneio_video io::video)
    if(_vneio_video_backend STREQUAL "ffmpeg")
        # SYSTEM: FFmpeg's headers are not ours to fix, so -Werror and MSVC's /W4 /WX (via /external:I) skip them.
        # A static vneio_video exports the libraries by full path for the final link.
        target_include_directories(vneio_video SYSTEM PRIVATE "${VNEIO_FFMPEG_INCLUDE_DIR}")
        target_link_libraries(vneio_video PRIVATE ${VNEIO_FFMPEG_LIBRARIES})
        if(WIN32)
            set_source_files_properties(src/vertexnova/io/video/ffmpeg_camera_dshow.cpp PROPERTIES
                COMPILE_DEFINITIONS "WIN32_LEAN_AND_MEAN;NOMINMAX")
            target_link_libraries(vneio_video PRIVATE ole32 oleaut32 strmiids)
        endif()
    elseif(_vneio_video_backend STREQUAL "avfoundation")
        target_link_libraries(vneio_video PRIVATE "-framework AVFoundation" "-framework CoreMedia"
                              "-framework CoreVideo" "-framework Foundation")
        set_source_files_properties(src/vertexnova/io/video/avfoundation_video_source.mm PROPERTIES
            COMPILE_OPTIONS "-fobjc-arc")
    endif()
    add_library(vne::io::video ALIAS vneio_video)
endif()

# =============================================================================
# Target: vneio_asset_io (requires mesh + image)
# =============================================================================
if(TARGET vneio_image AND TARGET vneio_mesh)
    add_library(vneio_asset_io ${_VNEIO_LIB_KIND} src/vertexnova/io/asset_io.cpp)
    vneio_configure_component(vneio_asset_io io::AssetIO)
    target_link_libraries(vneio_asset_io PUBLIC vneio_image vneio_mesh)
    add_library(vne::io::AssetIO ALIAS vneio_asset_io)
endif()

# =============================================================================
# Aggregate interface target: vneio (vne::io)
# =============================================================================
add_library(vneio INTERFACE)
target_include_directories(vneio INTERFACE
    $<BUILD_INTERFACE:${VNEIO_INCLUDE_DIR}>
    $<BUILD_INTERFACE:${VNEIO_GENERATED_INCLUDE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
foreach(_vneio_component IN ITEMS vneio_mesh vneio_image vneio_font vneio_video vneio_asset_io)
    if(TARGET ${_vneio_component})
        target_link_libraries(vneio INTERFACE ${_vneio_component})
    endif()
endforeach()
set_target_properties(vneio PROPERTIES EXPORT_NAME io)
add_library(vne::io ALIAS vneio)

# =============================================================================
# Tests and examples
# =============================================================================
if(VNEIO_BUILD_TESTS AND EXISTS "${VNEIO_ROOT}/tests/CMakeLists.txt")
    file(MAKE_DIRECTORY "${VNEIO_TEST_OUTPUT_DIR}")
    enable_testing()
    add_subdirectory(tests)
endif()
if(VNEIO_BUILD_EXAMPLES AND EXISTS "${VNEIO_ROOT}/examples/CMakeLists.txt")
    file(MAKE_DIRECTORY "${VNEIO_TEST_OUTPUT_DIR}")
    add_subdirectory(examples)
endif()

# =============================================================================
# Install and package config
# =============================================================================
#   find_package(VneIo 1.9 REQUIRED)
#   target_link_libraries(app PRIVATE vne::io)          # or vne::io::mesh / vne::io::image / ...
if(VNEIO_SKIP_INSTALL)
    return()
endif()

include(CMakePackageConfigHelpers)

set(VNEIO_INSTALL_TARGETS vneio)
foreach(_vneio_component IN ITEMS vneio_mesh vneio_image vneio_font vneio_video vneio_asset_io)
    if(TARGET ${_vneio_component})
        list(APPEND VNEIO_INSTALL_TARGETS ${_vneio_component})
    endif()
endforeach()
# A static vneio_image links in-tree NrrdIO / stb_image (when not merged as OBJECT): export them too. A shared one
# has them inside the library itself, so its consumers never see them (and NrrdIO would drag zlibstatic in).
if(TARGET vneio_image AND VNEIO_LIB_TYPE STREQUAL "static")
    foreach(_vneio_dep IN ITEMS ${VNEIO_NRRDIO_TARGET} ${VNEIO_STB_TARGET})
        if(TARGET ${_vneio_dep})
            get_target_property(_imported ${_vneio_dep} IMPORTED)
            get_target_property(_type ${_vneio_dep} TYPE)
            if(NOT _imported AND NOT _type STREQUAL "OBJECT_LIBRARY")
                list(APPEND VNEIO_INSTALL_TARGETS ${_vneio_dep})
            endif()
        endif()
    endforeach()
endif()

install(TARGETS ${VNEIO_INSTALL_TARGETS}
    EXPORT VneIoTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
# Windows + FFmpeg: ship the FFmpeg DLLs with vneio so installed applications start without FFmpeg on PATH.
if(WIN32 AND VNEIO_VIDEO_BACKEND_SELECTED STREQUAL "ffmpeg" AND VNEIO_FFMPEG_RUNTIME_DLLS)
    install(FILES ${VNEIO_FFMPEG_RUNTIME_DLLS} DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(DIRECTORY include/vertexnova/io/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/vertexnova/io
    FILES_MATCHING PATTERN "*.h"
)
install(FILES "${VNEIO_GENERATED_INCLUDE_DIR}/vertexnova/io/version.h"
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/vertexnova/io
)

set(VNEIO_CONFIG_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/VneIo")
install(EXPORT VneIoTargets
    FILE VneIoTargets.cmake
    NAMESPACE vne::
    DESTINATION ${VNEIO_CONFIG_INSTALL_DIR}
)

# What the installed config must find before VneIoTargets.cmake: private deps of static libraries
# appear in their link interface.
set(VNEIO_CONFIG_NEEDS_ZLIB FALSE)
set(VNEIO_CONFIG_NEEDS_ASSIMP FALSE)
if(VNEIO_LIB_TYPE STREQUAL "static")
    if(_vneio_zlib_target STREQUAL "ZLIB::ZLIB" OR (TARGET NrrdIO AND NRRDIO_USE_ZLIB))
        set(VNEIO_CONFIG_NEEDS_ZLIB TRUE)
    endif()
    if(VNEIO_ASSIMP_TARGET)
        set(VNEIO_CONFIG_NEEDS_ASSIMP TRUE)
    endif()
endif()
configure_package_config_file(
    "${VNEIO_ROOT}/cmake/VneIoConfig.cmake.in"
    "${PROJECT_BINARY_DIR}/VneIoConfig.cmake"
    INSTALL_DESTINATION ${VNEIO_CONFIG_INSTALL_DIR}
)
write_basic_package_version_file(
    "${PROJECT_BINARY_DIR}/VneIoConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${PROJECT_BINARY_DIR}/VneIoConfig.cmake"
    "${PROJECT_BINARY_DIR}/VneIoConfigVersion.cmake"
    DESTINATION ${VNEIO_CONFIG_INSTALL_DIR}
)

# LICENSE / CHANGELOG at the prefix root for a standalone install; under share/doc when VneIo is a subproject,
# so a parent's own LICENSE is never overwritten.
if(_VNEIO_IS_TOP_LEVEL)
    set(_vneio_doc_dir ".")
else()
    set(_vneio_doc_dir "${CMAKE_INSTALL_DATADIR}/doc/vneio")
endif()
foreach(_vneio_doc IN ITEMS LICENSE CHANGELOG.md)
    if(EXISTS "${VNEIO_ROOT}/${_vneio_doc}")
        install(FILES "${VNEIO_ROOT}/${_vneio_doc}" DESTINATION ${_vneio_doc_dir})
    endif()
endforeach()

#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# Library type, cache options, build presets (VNEIO_DEV / VNEIO_CI), coverage and sanitizers.
#
# Reads:  _VNEIO_IS_TOP_LEVEL
# Sets:   _VNEIO_LIB_KIND (STATIC or SHARED), VNEIO_COVERAGE_COMPILE_OPTIONS (coverage builds only),
#         every VNEIO_* option listed in cmake/README.md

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

# =============================================================================
# Coverage and sanitizers
# =============================================================================
# They change global flags, so they only apply when VneIo is the top-level project.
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

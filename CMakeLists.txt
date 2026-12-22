#==============================================================================
# Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   January 2026
#
# Autodoc:   yes
#==============================================================================

# VneIo - mesh, image, volume, font and video I/O (VertexNova core).
#
# This file only sets the project up and includes the cmake/ modules in order; cmake/README.md describes each
# module and every cache option.
#   1. Project, version, top-level detection, paths
#   2. cmake/VneIoOptions.cmake       library type, options, presets, coverage and sanitizers
#   3. cmake/VneIoPlatform.cmake      VNE_TARGET_PLATFORM
#   4. cmake/VneIoDocs.cmake          vneio_doc_doxygen
#   5. cmake/VneIoTargetHelpers.cmake warnings interface, vneio_configure_component()
#   6. cmake/VneIoDeps.cmake          vnecommon, vnelogging, Assimp, zlib, stb_image, NrrdIO
#   7. cmake/VneIoVideo.cmake         video backend selection (VNEIO_BUILD_VIDEO only)
#   8. src/CMakeLists.txt             vneio_mesh, vneio_image, vneio_font, vneio_video, vneio_asset_io, vneio
#   9. tests/ and examples/
#  10. cmake/VneIoInstall.cmake       install rules and find_package(VneIo) config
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
# Options, platform, compile helpers
# =============================================================================
include(VneIoOptions)
include(VneIoPlatform)
include(VneIoDocs)
include(VneIoTargetHelpers)

include(GNUInstallDirs)

# Public, installed version header (vertexnova/io/version.h).
configure_file("${VNEIO_ROOT}/cmake/version.h.in" "${VNEIO_GENERATED_INCLUDE_DIR}/vertexnova/io/version.h" @ONLY)

# =============================================================================
# Dependencies and video backend
# =============================================================================
include(VneIoDeps)
if(VNEIO_BUILD_VIDEO)
    include(VneIoVideo)
endif()

# =============================================================================
# Libraries
# =============================================================================
add_subdirectory(src)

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
include(VneIoInstall)

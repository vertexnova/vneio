#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   November 2026
#
# Autodoc:   yes
#==============================================================================

# Clean-tree smoke test: only an installed VneIo prefix + this directory (no VneIo source tree).
#   cmake -S ci/package_consumer -B <dir> -DCMAKE_PREFIX_PATH=<install-prefix> -DVNEIO_TESTDATA_DIR=<repo>/testdata

cmake_minimum_required(VERSION 3.16)
project(vneio_package_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(_ignored "${CMAKE_BUILD_TYPE}")  # passed by CI; unused with multi-config generators (Visual Studio)
find_package(VneIo 1.8 CONFIG REQUIRED)

foreach(_target IN ITEMS vne::io vne::io::mesh vne::io::image vne::io::AssetIO vne::io::dicom)
    if(NOT TARGET ${_target})
        message(FATAL_ERROR "Expected ${_target} after find_package(VneIo)")
    endif()
endforeach()
message(STATUS "VneIo ${VneIo_VERSION} (${VNEIO_LIB_TYPE}) found")

if(NOT VNEIO_TESTDATA_DIR)
    get_filename_component(VNEIO_TESTDATA_DIR "${CMAKE_CURRENT_LIST_DIR}/../../testdata" ABSOLUTE)
endif()
# The path ends up inside a C string literal: a Windows path such as D:\a\vneio would turn into \a and \v escapes.
string(REPLACE "\\" "/" VNEIO_TESTDATA_DIR "${VNEIO_TESTDATA_DIR}")

# Optional components get a real probe when installed and a stub otherwise: the sources never test build options.
set(_probe_sources main.cpp)
if(TARGET vne::io::font)
    list(APPEND _probe_sources probe_font.cpp)
else()
    list(APPEND _probe_sources probe_font_none.cpp)
endif()
if(TARGET vne::io::video)
    list(APPEND _probe_sources probe_video.cpp)
else()
    list(APPEND _probe_sources probe_video_none.cpp)
endif()
add_executable(vneio_consumer ${_probe_sources})
target_link_libraries(vneio_consumer PRIVATE vne::io)
target_compile_definitions(vneio_consumer PRIVATE "VNEIO_TESTDATA_DIR=\"${VNEIO_TESTDATA_DIR}\"")

enable_testing()
add_test(NAME vneio_consumer COMMAND vneio_consumer)

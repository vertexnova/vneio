#==============================================================================
# Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   April 2026
#
# Autodoc:   yes
#==============================================================================

# VneIo examples — headless asset I/O demos (no window, no renderer).
# Default: OFF. Local dev: -DVNEIO_DEV=ON turns examples ON. CI/coverage: OFF.

cmake_minimum_required(VERSION 3.16)
project(VneIoExamples)

if(VNE_TARGET_PLATFORM STREQUAL "iOS" OR VNE_TARGET_PLATFORM STREQUAL "visionOS" OR VNE_TARGET_PLATFORM STREQUAL "Web")
    message(STATUS "VneIo examples disabled for ${VNE_TARGET_PLATFORM}")
    return()
endif()
if(NOT TARGET vneio_asset_io)
    message(STATUS "VneIo examples require vneio_asset_io; skipping.")
    return()
endif()

set(VNEIO_EXAMPLES_COMMON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/common)

# -----------------------------------------------------------------------------
# Helper — one line per example in subdirectory CMakeLists files.
# Usage: vne_add_example(<TargetName> main.cpp XX_example.cpp)
# -----------------------------------------------------------------------------
function(vne_add_example target_name)
    add_executable(${target_name} ${ARGN})
    target_include_directories(${target_name} PRIVATE ${VNEIO_EXAMPLES_COMMON_DIR})
    # Examples configure vnelogging themselves (LoggingGuard), so they link it directly.
    target_link_libraries(${target_name} PRIVATE vne::io vne::logging $<BUILD_INTERFACE:VneIoWarnings>)
    target_compile_definitions(${target_name} PRIVATE
        "VNEIO_TESTDATA_DIR=\"${VNEIO_TESTDATA_DIR}\""
        "VNEIO_TEST_OUTPUT_DIR=\"${VNEIO_TEST_OUTPUT_DIR}\""
    )
    set_target_properties(${target_name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/examples")
endfunction()

add_subdirectory(01_library_info)
add_subdirectory(02_image_loading)
add_subdirectory(03_volume_loading)
add_subdirectory(04_volume_export)
add_subdirectory(05_mesh_loading)
add_subdirectory(06_asset_registry)
add_subdirectory(07_performance)
add_subdirectory(08_volume_preview)
add_subdirectory(09_mesh_processing)
if(TARGET vneio_font)
    add_subdirectory(10_font_atlas)
endif()
if(TARGET vneio_video)
    add_subdirectory(11_video_frames)
endif()

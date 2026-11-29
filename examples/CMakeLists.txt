#==============================================================================
# Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   April 2026
#
# Autodoc:   yes
#==============================================================================

# VneIo examples - headless asset I/O demos (no window, no renderer).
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
# Helper - one line per example in subdirectory CMakeLists files.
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

vne_add_example(01_LibraryInfo 01_library_info.cpp)
vne_add_example(02_ImageLoading 02_image_loading.cpp)
vne_add_example(03_VolumeLoading 03_volume_loading.cpp)
vne_add_example(04_VolumeExport 04_volume_export.cpp)
vne_add_example(05_MeshLoading 05_mesh_loading.cpp)
vne_add_example(06_AssetRegistry 06_asset_registry.cpp)
vne_add_example(07_Performance 07_performance.cpp)
vne_add_example(08_VolumePreview 08_volume_preview.cpp)
vne_add_example(09_MeshProcessing 09_mesh_processing.cpp)
if(TARGET vneio_font)
    vne_add_example(10_FontAtlas 10_font_atlas.cpp)
endif()
if(TARGET vneio_video)
    vne_add_example(11_VideoFrames 11_video_frames.cpp)
endif()

#==============================================================================
# Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   January 2026
#
# Autodoc:   yes
#==============================================================================

# VneIo tests (Google Test). Optional features get their own test files, which are added here only when
# the feature is built: sources never test build options with #if.

cmake_minimum_required(VERSION 3.16)

project(TestVneIo)

if(VNE_TARGET_PLATFORM STREQUAL "iOS" OR VNE_TARGET_PLATFORM STREQUAL "visionOS" OR VNE_TARGET_PLATFORM STREQUAL "Web")
    message(STATUS "VneIo tests disabled for ${VNE_TARGET_PLATFORM}")
    return()
endif()
if(NOT TARGET vneio_mesh OR NOT TARGET vneio_image)
    message(STATUS "VneIo tests require VNEIO_BUILD_MESH and VNEIO_BUILD_IMAGE; skipping.")
    return()
endif()

#-----------------------------------------------------------------------------
# Google Test: deps/external submodule, then system, then FetchContent (pinned)
#-----------------------------------------------------------------------------
if(TARGET gtest_main AND TARGET gmock)
    set(GTEST_LIBRARIES gtest_main gmock)
elseif(EXISTS "${VNEIO_ROOT}/deps/external/googletest/CMakeLists.txt")
    # Static gtest regardless of the parent's BUILD_SHARED_LIBS (function scope keeps it local).
    function(_vneio_add_googletest)
        set(BUILD_SHARED_LIBS OFF)
        set(INSTALL_GTEST OFF)
        add_subdirectory("${VNEIO_ROOT}/deps/external/googletest" "${PROJECT_BINARY_DIR}/deps/external/googletest")
    endfunction()
    _vneio_add_googletest()
    set(GTEST_LIBRARIES gtest_main gmock)
else()
    find_package(GTest QUIET)
    if(GTest_FOUND)
        set(GTEST_LIBRARIES GTest::gtest_main GTest::gmock)
    else()
        include(FetchContent)
        FetchContent_Declare(googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG        v1.14.0
        )
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
        set(GTEST_LIBRARIES gtest_main gmock)
    endif()
endif()
include(GoogleTest)
foreach(_vneio_ext_gtest IN ITEMS gtest gtest_main gmock gmock_main)
    vneio_target_suppress_external_warnings("${_vneio_ext_gtest}")
endforeach()

#-----------------------------------------------------------------------------
# Test sources
#-----------------------------------------------------------------------------
set(TEST_SOURCES
    main.cpp
    asset_io_test.cpp
    archive/gzip_test.cpp
    archive/tar_reader_test.cpp
    common/paths_test.cpp
    common/referenced_path_test.cpp
    common/safe_size_test.cpp
    common/status_test.cpp
    image/image_test.cpp
    image/stb_image_loader_test.cpp
    mesh/assimp_loader_test.cpp
    mesh/mesh_exporter_test.cpp
    mesh/mesh_test.cpp
    mesh/mesh_utils_test.cpp
    volume/gzip_flat_volume_loader_test.cpp
    volume/mhd_loader_test.cpp
    volume/nrrd_loader_test.cpp
    volume/tar_slice_volume_loader_test.cpp
    volume/volume_exporter_test.cpp
    volume/volume_file_loader_test.cpp
    volume/volume_format_test.cpp
    volume/volume_test.cpp
    volume/volume_utils_test.cpp
)
# Font tests exist only when the font component is built.
if(TARGET vneio_font)
    list(APPEND TEST_SOURCES font/font_atlas_test.cpp font/msdf_atlas_loader_test.cpp font/sdf_atlas_generator_test.cpp)
endif()
# Video: the null-source/factory tests always run when the component is built; the decode tests need a real
# backend (FFmpeg or AVFoundation).
if(TARGET vneio_video)
    list(APPEND TEST_SOURCES video/video_source_test.cpp)
    if(VNEIO_VIDEO_BACKEND_SELECTED STREQUAL "ffmpeg" OR VNEIO_VIDEO_BACKEND_SELECTED STREQUAL "avfoundation")
        list(APPEND TEST_SOURCES video/video_decode_test.cpp)
    endif()
    # FFmpeg-only behaviour (close() interrupting blocked I/O); the test serves a stream over BSD sockets.
    if(VNEIO_VIDEO_BACKEND_SELECTED STREQUAL "ffmpeg" AND UNIX)
        list(APPEND TEST_SOURCES video/ffmpeg_video_source_test.cpp)
    endif()
endif()
# USD tests only when the in-tree Assimp was built with its USD importer.
if(VNEIO_BUILD_USD AND TARGET assimp AND ASSIMP_BUILD_USD_IMPORTER)
    list(APPEND TEST_SOURCES mesh/assimp_loader_usd_test.cpp)
endif()

add_executable(TestVneIo ${TEST_SOURCES})

target_include_directories(TestVneIo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${VNEIO_SRC_DIR})
target_link_libraries(TestVneIo PRIVATE ${GTEST_LIBRARIES} vne::io::AssetIO $<BUILD_INTERFACE:VneIoWarnings>)
if(TARGET vneio_font)
    target_link_libraries(TestVneIo PRIVATE vne::io::font)
endif()
if(TARGET vneio_video)
    target_link_libraries(TestVneIo PRIVATE vne::io::video)
    if(COMMAND vneio_stage_ffmpeg_runtime)
        vneio_stage_ffmpeg_runtime(TestVneIo)  # Windows: the FFmpeg DLLs next to the test binary
    endif()
endif()
target_compile_definitions(TestVneIo PRIVATE
    "VNEIO_TESTDATA_DIR=\"${VNEIO_TESTDATA_DIR}\""
    "VNEIO_TEST_OUTPUT_DIR=\"${VNEIO_TEST_OUTPUT_DIR}\""
)

# Shared DLL + tests: consumers see VNEIO_DLL / dllimport; MSVC C4251 on STL members of exported classes.
get_target_property(_vneio_test_asset_io_type vneio_asset_io TYPE)
if(MSVC AND _vneio_test_asset_io_type STREQUAL "SHARED_LIBRARY")
    target_compile_options(TestVneIo PRIVATE /wd4251 /wd4275)
endif()

# Run from the project root so relative testdata paths resolve too.
add_test(NAME vneio.test COMMAND TestVneIo)
set_tests_properties(vneio.test PROPERTIES WORKING_DIRECTORY ${VNEIO_ROOT})

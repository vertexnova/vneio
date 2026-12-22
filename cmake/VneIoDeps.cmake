#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# Dependencies. Each one is taken from the parent project when it already defines the target, otherwise
# from deps/, otherwise from find_package.
#   vnecommon, vnelogging   always (deps/internal)
#   Threads                 always
#   Assimp                  VNEIO_BUILD_MESH (deps/external/assimp, always static in-tree)
#   zlib                    VNEIO_BUILD_IMAGE (system ZLIB, Assimp's zlibstatic, or the Emscripten port)
#   stb_image, NrrdIO       VNEIO_BUILD_IMAGE (deps/external, merged into vneio_image)
#
# Sets:   VNEIO_ASSIMP_TARGET, VNEIO_STB_TARGET, VNEIO_NRRDIO_TARGET (empty when not used),
#         _vneio_zlib_target, _vneio_zlib_emscripten_port, _vneio_assimp_zlib_includes
#         (read by src/CMakeLists.txt and VneIoInstall.cmake)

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

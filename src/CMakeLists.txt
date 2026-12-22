#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# VneIo component libraries and the aggregate target:
#   vneio_mesh      vne::io::mesh      VNEIO_BUILD_MESH, and Assimp was found
#   vneio_image     vne::io::image     VNEIO_BUILD_IMAGE (image + volume)
#   vneio_font      vne::io::font      VNEIO_BUILD_FONT, needs vneio_image
#   vneio_video     vne::io::video     VNEIO_BUILD_VIDEO (backend from cmake/VneIoVideo.cmake)
#   vneio_asset_io  vne::io::AssetIO   when both vneio_mesh and vneio_image exist
#   vneio           vne::io            INTERFACE target linking every component that was built
#
# Every component library is <static|shared> per VNEIO_LIB_TYPE and set up by vneio_configure_component()
# (cmake/VneIoTargetHelpers.cmake). Dependencies come from cmake/VneIoDeps.cmake.
#
# Each target lists its headers next to its sources (public ones under include/, private ones here), so IDEs such
# as Qt Creator show them in the project tree. Headers are not compiled; listing them changes nothing in the build.

set(_vneio_inc "${VNEIO_INCLUDE_DIR}/vertexnova/io")

# =============================================================================
# Target: vneio_mesh
# =============================================================================
if(VNEIO_BUILD_MESH AND VNEIO_ASSIMP_TARGET)
    add_library(vneio_mesh ${_VNEIO_LIB_KIND}
        ${_vneio_inc}/mesh/assimp_loader.h
        ${_vneio_inc}/mesh/mesh.h
        ${_vneio_inc}/mesh/mesh_exporter.h
        ${_vneio_inc}/mesh/mesh_loader.h
        ${_vneio_inc}/mesh/mesh_utils.h
        vertexnova/io/mesh/assimp_loader.cpp
        vertexnova/io/mesh/assimp_reader.h
        vertexnova/io/mesh/assimp_reader.cpp
        vertexnova/io/mesh/mesh_exporter_obj.cpp
        vertexnova/io/mesh/mesh_utils.cpp
    )
    vneio_configure_component(vneio_mesh io::mesh)
    target_link_libraries(vneio_mesh PRIVATE ${VNEIO_ASSIMP_TARGET})
    add_library(vne::io::mesh ALIAS vneio_mesh)
endif()

# =============================================================================
# Target: vneio_image (image and volume, one library; vne::io::image covers both)
# =============================================================================
if(VNEIO_BUILD_IMAGE)
    # 2D images (stb_image).
    set(_vneio_image_sources
        ${_vneio_inc}/image/image.h
        ${_vneio_inc}/image/image_loader.h
        ${_vneio_inc}/image/stb_image_loader.h
        vertexnova/io/image/image.cpp
        vertexnova/io/image/stb_image_loader.cpp
    )
    # Volumes: NRRD and MHD (NrrdIO), tar slice stacks, gzip flat volumes, exporters.
    set(_vneio_volume_sources
        ${_vneio_inc}/volume/gzip_flat_volume_loader.h
        ${_vneio_inc}/volume/mhd_loader.h
        ${_vneio_inc}/volume/nrrd_loader.h
        ${_vneio_inc}/volume/tar_slice_volume_loader.h
        ${_vneio_inc}/volume/volume.h
        ${_vneio_inc}/volume/volume_exporter.h
        ${_vneio_inc}/volume/volume_file_loader.h
        ${_vneio_inc}/volume/volume_format.h
        ${_vneio_inc}/volume/volume_loader.h
        ${_vneio_inc}/volume/volume_utils.h
        vertexnova/io/volume/nrrd_loader.cpp
        vertexnova/io/volume/nrrd_reader.h
        vertexnova/io/volume/nrrd_reader.cpp
        vertexnova/io/volume/mhd_loader.cpp
        vertexnova/io/volume/mhd_reader.h
        vertexnova/io/volume/mhd_reader.cpp
        vertexnova/io/volume/tar_slice_volume_loader.cpp
        vertexnova/io/volume/tar_slice_volume_reader.h
        vertexnova/io/volume/tar_slice_volume_reader.cpp
        vertexnova/io/volume/gzip_flat_volume_loader.cpp
        vertexnova/io/volume/gzip_flat_volume_reader.h
        vertexnova/io/volume/gzip_flat_volume_reader.cpp
        vertexnova/io/volume/volume_format.cpp
        vertexnova/io/volume/volume_dispatcher.h
        vertexnova/io/volume/volume_dispatcher.cpp
        vertexnova/io/volume/volume_file_loader.cpp
        vertexnova/io/volume/volume_utils.cpp
        vertexnova/io/volume/volume_exporter_nrrd.cpp
        vertexnova/io/volume/volume_exporter_mhd.cpp
    )
    # Archive reading (gzip, tar), internal to vneio: today only the volume readers use it. Exactly one gzip
    # backend, chosen by whether zlib is available.
    set(_vneio_archive_sources
        vertexnova/io/archive/gzip.h
        vertexnova/io/archive/gzip.cpp
        vertexnova/io/archive/tar_reader.h
        vertexnova/io/archive/tar_reader.cpp
    )
    if(_vneio_zlib_target OR _vneio_zlib_emscripten_port)
        list(APPEND _vneio_archive_sources vertexnova/io/archive/gzip_zlib.cpp)
    else()
        list(APPEND _vneio_archive_sources vertexnova/io/archive/gzip_null.cpp)
    endif()
    # Shared helpers (headers only).
    set(_vneio_common_sources
        ${_vneio_inc}/common/binary_io.h
        ${_vneio_inc}/common/paths.h
        ${_vneio_inc}/common/referenced_path.h
        ${_vneio_inc}/common/safe_size.h
        ${_vneio_inc}/common/status.h
    )
    add_library(vneio_image ${_VNEIO_LIB_KIND}
        ${_vneio_image_sources} ${_vneio_volume_sources} ${_vneio_archive_sources} ${_vneio_common_sources})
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
        ${_vneio_inc}/font/font_atlas.h
        ${_vneio_inc}/font/msdf_atlas_loader.h
        ${_vneio_inc}/font/sdf_atlas_generator.h
        vertexnova/io/font/font_atlas.cpp
        vertexnova/io/font/msdf_atlas_loader.cpp
        vertexnova/io/font/sdf_atlas_generator.cpp
    )
    vneio_configure_component(vneio_font io::font)
    target_link_libraries(vneio_font PUBLIC vneio_image)
    # stb_truetype and RapidJSON are third-party: system include paths keep their warnings out of the build.
    target_include_directories(vneio_font SYSTEM PRIVATE "${VNEIO_EXTERNAL_DIR}/stb_truetype" "${VNEIO_EXTERNAL_DIR}/rapidjson/include")
    add_library(vne::io::font ALIAS vneio_font)
endif()

# =============================================================================
# Target: vneio_video (opt-in; the backend was chosen in cmake/VneIoVideo.cmake)
# =============================================================================
if(VNEIO_BUILD_VIDEO)
    # null_video_source.cpp is always built; exactly one backend file defines createVideoSource().
    set(_vneio_video_sources
        ${_vneio_inc}/video/video_source.h
        vertexnova/io/video/null_video_source.cpp
        vertexnova/io/video/${_vneio_video_backend_file})
    if(_vneio_video_backend STREQUAL "ffmpeg")
        list(APPEND _vneio_video_sources vertexnova/io/video/ffmpeg_camera.h vertexnova/io/video/${_vneio_camera_file})
    endif()

    add_library(vneio_video ${_VNEIO_LIB_KIND} ${_vneio_video_sources})
    vneio_configure_component(vneio_video io::video)
    if(_vneio_video_backend STREQUAL "ffmpeg")
        # SYSTEM: FFmpeg's headers are not ours to fix, so -Werror and MSVC's /W4 /WX (via /external:I) skip them.
        # A static vneio_video exports the libraries by full path for the final link.
        target_include_directories(vneio_video SYSTEM PRIVATE "${VNEIO_FFMPEG_INCLUDE_DIR}")
        target_link_libraries(vneio_video PRIVATE ${VNEIO_FFMPEG_LIBRARIES})
        if(WIN32)
            set_source_files_properties(vertexnova/io/video/ffmpeg_camera_dshow.cpp PROPERTIES
                COMPILE_DEFINITIONS "WIN32_LEAN_AND_MEAN;NOMINMAX")
            target_link_libraries(vneio_video PRIVATE ole32 oleaut32 strmiids)
        endif()
    elseif(_vneio_video_backend STREQUAL "avfoundation")
        target_link_libraries(vneio_video PRIVATE "-framework AVFoundation" "-framework CoreMedia"
                              "-framework CoreVideo" "-framework Foundation")
        set_source_files_properties(vertexnova/io/video/avfoundation_video_source.mm PROPERTIES
            COMPILE_OPTIONS "-fobjc-arc")
    endif()
    add_library(vne::io::video ALIAS vneio_video)
endif()

# =============================================================================
# Target: vneio_asset_io (requires mesh + image)
# =============================================================================
if(TARGET vneio_image AND TARGET vneio_mesh)
    add_library(vneio_asset_io ${_VNEIO_LIB_KIND}
        ${_vneio_inc}/asset_io.h
        ${_vneio_inc}/asset_loader.h
        ${_vneio_inc}/load_request.h
        vertexnova/io/asset_io.cpp
    )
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
# Headers that belong to no single component. INTERFACE libraries accept (IDE-only) sources from CMake 3.19.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    target_sources(vneio PRIVATE
        ${_vneio_inc}/export.h
        ${_vneio_inc}/vneio.h
        "${VNEIO_GENERATED_INCLUDE_DIR}/vertexnova/io/version.h"
    )
endif()
set_target_properties(vneio PROPERTIES EXPORT_NAME io)
add_library(vne::io ALIAS vneio)

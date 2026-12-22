#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# Install rules and the CMake package config (skipped when VNEIO_SKIP_INSTALL is ON). Consumers use:
#   find_package(VneIo 1.9 REQUIRED)
#   target_link_libraries(app PRIVATE vne::io)          # or vne::io::mesh / vne::io::image / ...
#
# Installs the component libraries, the static-only in-tree deps they need (NrrdIO, stb_image), the public
# headers and version.h, VneIoTargets.cmake, VneIoConfig.cmake (from VneIoConfig.cmake.in) with its version
# file, the FFmpeg DLLs on Windows, and LICENSE / CHANGELOG.md.
#
# Reads:  the component targets from src/CMakeLists.txt, VNEIO_NRRDIO_TARGET, VNEIO_STB_TARGET,
#         VNEIO_ASSIMP_TARGET, _vneio_zlib_target (VneIoDeps.cmake), VNEIO_VIDEO_BACKEND_SELECTED and
#         VNEIO_FFMPEG_RUNTIME_DLLS (VneIoVideo.cmake)

if(NOT VNEIO_SKIP_INSTALL)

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

endif()

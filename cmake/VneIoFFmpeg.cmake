#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   July 2026
#
# Autodoc:   yes
#==============================================================================

# Finds FFmpeg (libavformat, libavcodec, libavutil, libswscale; libavdevice optional, needed for cameras).
# Set FFMPEG_ROOT (CMake variable or environment) to use a specific install.
#
# Sets:
#   VNEIO_FFMPEG_FOUND          TRUE when the required libraries and headers were found
#   VNEIO_FFMPEG_HAS_AVDEVICE   TRUE when libavdevice was found too
#   VNEIO_FFMPEG_INCLUDE_DIR    include directory
#   VNEIO_FFMPEG_LIBRARIES      full paths of the libraries to link
#   VNEIO_FFMPEG_RUNTIME_DLLS   Windows only: the DLLs next to the import libraries (<root>/bin), to stage and install
#
# Defines vneio_stage_ffmpeg_runtime(<target>): on Windows, copies VNEIO_FFMPEG_RUNTIME_DLLS next to <target> after
# each build so it runs without FFmpeg on PATH; elsewhere it does nothing.
#
# FFmpeg is licensed under the LGPL (or GPL, depending on how it was configured). VneIo only links it, and
# should be linked dynamically so applications can replace the library; see docs/vertexnova/io/vneio.md.

include_guard(GLOBAL)

# find_path/find_library cache their results, so a changed FFMPEG_ROOT would otherwise keep the old install.
# Forget them whenever the requested root differs from the one they were found with.
set(_vneio_ffmpeg_requested_root "${FFMPEG_ROOT}|$ENV{FFMPEG_ROOT}")
if(DEFINED VNEIO_FFMPEG_SEARCHED_ROOT AND NOT VNEIO_FFMPEG_SEARCHED_ROOT STREQUAL _vneio_ffmpeg_requested_root)
    message(STATUS "VneIo FFmpeg: FFMPEG_ROOT changed; searching again")
    foreach(_vneio_ffmpeg_cached IN ITEMS INCLUDE_DIR AVFORMAT_LIBRARY AVCODEC_LIBRARY AVUTIL_LIBRARY SWSCALE_LIBRARY
                                          AVDEVICE_LIBRARY)
        unset(VNEIO_FFMPEG_${_vneio_ffmpeg_cached} CACHE)
    endforeach()
endif()
set(VNEIO_FFMPEG_SEARCHED_ROOT "${_vneio_ffmpeg_requested_root}" CACHE INTERNAL "FFMPEG_ROOT the FFmpeg search used")

# FFMPEG_ROOT goes in HINTS, which are searched before the system directories, so it wins over a system FFmpeg;
# the usual install locations below are PATHS, searched after them.
set(_vneio_ffmpeg_hints "")
foreach(_vneio_ffmpeg_root IN ITEMS "${FFMPEG_ROOT}" "$ENV{FFMPEG_ROOT}")
    if(_vneio_ffmpeg_root AND EXISTS "${_vneio_ffmpeg_root}")
        list(APPEND _vneio_ffmpeg_hints "${_vneio_ffmpeg_root}")
    endif()
endforeach()
set(_vneio_ffmpeg_roots "")
if(WIN32)
    foreach(_vneio_ffmpeg_win_root IN ITEMS "C:/ffmpeg" "C:/tools/ffmpeg" "$ENV{ProgramFiles}/ffmpeg")
        if(_vneio_ffmpeg_win_root AND EXISTS "${_vneio_ffmpeg_win_root}")
            list(APPEND _vneio_ffmpeg_roots "${_vneio_ffmpeg_win_root}")
        endif()
    endforeach()
    set(_vneio_ffmpeg_lib_suffixes lib lib/x64)
else()
    list(APPEND _vneio_ffmpeg_roots /opt/homebrew /usr/local /usr)
    set(_vneio_ffmpeg_lib_suffixes lib lib64)
endif()

find_path(VNEIO_FFMPEG_INCLUDE_DIR NAMES libavformat/avformat.h HINTS ${_vneio_ffmpeg_hints} PATHS ${_vneio_ffmpeg_roots}
          PATH_SUFFIXES include)

set(VNEIO_FFMPEG_LIBRARIES "")
set(_vneio_ffmpeg_libs_ok TRUE)
set(VNEIO_FFMPEG_HAS_AVDEVICE FALSE)
foreach(_comp IN ITEMS avformat avcodec avutil swscale avdevice)
    string(TOUPPER "${_comp}" _comp_upper)
    find_library(VNEIO_FFMPEG_${_comp_upper}_LIBRARY NAMES ${_comp} lib${_comp} HINTS ${_vneio_ffmpeg_hints}
                 PATHS ${_vneio_ffmpeg_roots} PATH_SUFFIXES ${_vneio_ffmpeg_lib_suffixes})
    if(VNEIO_FFMPEG_${_comp_upper}_LIBRARY)
        list(APPEND VNEIO_FFMPEG_LIBRARIES "${VNEIO_FFMPEG_${_comp_upper}_LIBRARY}")
        if(_comp STREQUAL "avdevice")
            set(VNEIO_FFMPEG_HAS_AVDEVICE TRUE)
        endif()
    elseif(NOT _comp STREQUAL "avdevice")
        set(_vneio_ffmpeg_libs_ok FALSE)
    endif()
endforeach()
# libavdevice needs its header as well.
if(VNEIO_FFMPEG_HAS_AVDEVICE AND NOT EXISTS "${VNEIO_FFMPEG_INCLUDE_DIR}/libavdevice/avdevice.h")
    set(VNEIO_FFMPEG_HAS_AVDEVICE FALSE)
endif()

if(VNEIO_FFMPEG_INCLUDE_DIR AND _vneio_ffmpeg_libs_ok)
    set(VNEIO_FFMPEG_FOUND TRUE)
    message(STATUS "VneIo FFmpeg: found (include=${VNEIO_FFMPEG_INCLUDE_DIR}, avdevice=${VNEIO_FFMPEG_HAS_AVDEVICE})")
else()
    set(VNEIO_FFMPEG_FOUND FALSE)
    message(STATUS "VneIo FFmpeg: not found (set FFMPEG_ROOT to an install with libavformat/avcodec/avutil/swscale)")
endif()

# Windows: FFmpeg's shared builds keep the import libraries in lib/ and the DLLs in bin/ (avformat-61.dll, ...).
set(VNEIO_FFMPEG_RUNTIME_DLLS "")
if(WIN32 AND VNEIO_FFMPEG_FOUND)
    foreach(_vneio_ffmpeg_lib IN LISTS VNEIO_FFMPEG_LIBRARIES)
        get_filename_component(_vneio_ffmpeg_lib_dir "${_vneio_ffmpeg_lib}" DIRECTORY)
        get_filename_component(_vneio_ffmpeg_lib_name "${_vneio_ffmpeg_lib}" NAME_WE)
        string(REGEX REPLACE "^lib" "" _vneio_ffmpeg_lib_name "${_vneio_ffmpeg_lib_name}")
        # bin/ is a sibling of lib/ (or of lib/x64).
        file(GLOB _vneio_ffmpeg_dlls
             "${_vneio_ffmpeg_lib_dir}/../bin/${_vneio_ffmpeg_lib_name}*.dll"
             "${_vneio_ffmpeg_lib_dir}/../../bin/${_vneio_ffmpeg_lib_name}*.dll")
        list(APPEND VNEIO_FFMPEG_RUNTIME_DLLS ${_vneio_ffmpeg_dlls})
    endforeach()
    # avformat and avcodec depend on these even though VneIo does not link them.
    if(VNEIO_FFMPEG_RUNTIME_DLLS)
        list(GET VNEIO_FFMPEG_RUNTIME_DLLS 0 _vneio_ffmpeg_first_dll)
        get_filename_component(_vneio_ffmpeg_bin_dir "${_vneio_ffmpeg_first_dll}" DIRECTORY)
        file(GLOB _vneio_ffmpeg_extra_dlls "${_vneio_ffmpeg_bin_dir}/swresample*.dll" "${_vneio_ffmpeg_bin_dir}/avfilter*.dll"
             "${_vneio_ffmpeg_bin_dir}/postproc*.dll")
        list(APPEND VNEIO_FFMPEG_RUNTIME_DLLS ${_vneio_ffmpeg_extra_dlls})
        list(REMOVE_DUPLICATES VNEIO_FFMPEG_RUNTIME_DLLS)
        message(STATUS "VneIo FFmpeg: runtime DLLs in ${_vneio_ffmpeg_bin_dir}")
    else()
        message(STATUS "VneIo FFmpeg: no runtime DLLs found next to the import libraries; put FFmpeg's bin on PATH")
    endif()
endif()

function(vneio_stage_ffmpeg_runtime target_name)
    if(NOT WIN32 OR NOT VNEIO_FFMPEG_RUNTIME_DLLS OR NOT TARGET ${target_name})
        return()
    endif()
    add_custom_command(TARGET ${target_name} POST_BUILD
                       COMMAND ${CMAKE_COMMAND} -E copy_if_different ${VNEIO_FFMPEG_RUNTIME_DLLS}
                               "$<TARGET_FILE_DIR:${target_name}>"
                       COMMENT "Staging FFmpeg DLLs next to ${target_name}"
                       VERBATIM)
endfunction()

mark_as_advanced(VNEIO_FFMPEG_INCLUDE_DIR VNEIO_FFMPEG_AVFORMAT_LIBRARY VNEIO_FFMPEG_AVCODEC_LIBRARY
                 VNEIO_FFMPEG_AVUTIL_LIBRARY VNEIO_FFMPEG_SWSCALE_LIBRARY VNEIO_FFMPEG_AVDEVICE_LIBRARY)

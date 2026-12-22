#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   December 2026
#
# Autodoc:   yes
#==============================================================================

# Warning interface and the helpers every VneIo component library uses.
#
# Defines:
#   VneIoWarnings (alias vne::io::Warnings)              warning flags for VneIo's own sources
#   vneio_target_suppress_external_warnings(<target>)    silences an in-tree third-party target
#   vneio_configure_component(<target> <export-name>)    common setup for a component library
#   _vneio_link_or_merge(<target> <dep>)                 merges an OBJECT library, links anything else
#
# Reads:  VNEIO_ROOT, VNEIO_INCLUDE_DIR, VNEIO_GENERATED_INCLUDE_DIR, VNEIO_SRC_DIR, _VNEIO_LIB_KIND,
#         VNEIO_COVERAGE_COMPILE_OPTIONS

# Warnings apply to VneIo's own sources only; consumers never inherit them (linked as BUILD_INTERFACE PRIVATE).
add_library(VneIoWarnings INTERFACE)
if(EXISTS "${VNEIO_ROOT}/cmake/vnecmake/modules/ProjectWarnings.cmake")
    include(ProjectWarnings)
    set_project_warnings(VneIoWarnings)
else()
    target_compile_options(VneIoWarnings INTERFACE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
    )
endif()
add_library(vne::io::Warnings ALIAS VneIoWarnings)

# Third-party targets built in-tree: never use VneIo's strict warnings.
function(vneio_target_suppress_external_warnings target_name)
    if(NOT TARGET "${target_name}")
        return()
    endif()
    get_target_property(_imported "${target_name}" IMPORTED)
    get_target_property(_type "${target_name}" TYPE)
    if(_imported OR _type STREQUAL "INTERFACE_LIBRARY")
        return()
    endif()
    if(MSVC)
        target_compile_options("${target_name}" PRIVATE /W0)
    else()
        target_compile_options("${target_name}" PRIVATE $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:-w>)
    endif()
endfunction()

# Common setup for every VneIo component library.
#   vneio_configure_component(<target> <export-name>)
function(vneio_configure_component target_name export_name)
    target_compile_features(${target_name} PUBLIC cxx_std_20)
    target_include_directories(${target_name}
        PUBLIC
            $<BUILD_INTERFACE:${VNEIO_INCLUDE_DIR}>
            $<BUILD_INTERFACE:${VNEIO_GENERATED_INCLUDE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE
            ${VNEIO_SRC_DIR}
    )
    # Copy the warning flags instead of linking VneIoWarnings, so nothing about them reaches the export.
    target_compile_options(${target_name} PRIVATE $<TARGET_PROPERTY:VneIoWarnings,INTERFACE_COMPILE_OPTIONS>)
    if(VNEIO_COVERAGE_COMPILE_OPTIONS)
        target_compile_options(${target_name} PRIVATE ${VNEIO_COVERAGE_COMPILE_OPTIONS})
    endif()
    target_link_libraries(${target_name} PRIVATE vne::logging)
    set_target_properties(${target_name} PROPERTIES EXPORT_NAME ${export_name})
    if(_VNEIO_LIB_KIND STREQUAL "SHARED")
        target_compile_definitions(${target_name} PRIVATE VNEIO_BUILDING_DLL INTERFACE VNEIO_DLL)
        set_target_properties(${target_name} PROPERTIES
            VERSION ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
        )
        if(MSVC)
            target_compile_options(${target_name} PRIVATE /wd4251 /wd4275)
        else()
            set_target_properties(${target_name} PROPERTIES
                CXX_VISIBILITY_PRESET hidden
                VISIBILITY_INLINES_HIDDEN ON
            )
            # Installed libraries find their siblings (the other vneio libraries and libvnelogging) in their own
            # directory. Without this the install step empties the runtime path, and on Linux a library's
            # dependencies are searched with that library's RUNPATH, not the executable's.
            if(APPLE)
                set_target_properties(${target_name} PROPERTIES INSTALL_RPATH "@loader_path")
            else()
                set_target_properties(${target_name} PROPERTIES INSTALL_RPATH "$ORIGIN")
            endif()
        endif()
    endif()
    if(MSVC)
        target_compile_definitions(${target_name} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endfunction()

# Links an in-tree dependency: OBJECT libraries are merged into the component, others are linked.
function(_vneio_link_or_merge target_name dep)
    get_target_property(_imported ${dep} IMPORTED)
    get_target_property(_type ${dep} TYPE)
    if(NOT _imported AND _type STREQUAL "OBJECT_LIBRARY")
        target_sources(${target_name} PRIVATE $<TARGET_OBJECTS:${dep}>)
        add_dependencies(${target_name} ${dep})
    else()
        target_link_libraries(${target_name} PRIVATE ${dep})
    endif()
endfunction()

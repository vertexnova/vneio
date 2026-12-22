#!/usr/bin/env bash

#==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   November 2026
#
# Autodoc:   yes
#==============================================================================

# Smoke-test an installed prefix: configure, build and run the clean consumer in
# ci/package_consumer, which uses find_package(VneIo CONFIG). Catches broken exports,
# namespaces, missing dependencies, and (for shared installs) run-time library lookup.
#
# Usage: scripts/ci/verify_vneio_package.sh <install-prefix> [build-type]
#   install-prefix  directory passed to `cmake --install --prefix`
#   build-type      Debug|Release|... (default: Release); for multi-config generators too
#
# Environment:
#   VNEIO_EXTRA_PREFIX_PATH  extra CMAKE_PREFIX_PATH entries (e.g. the Homebrew prefix on macOS)
#   RUNNER_TEMP / TMPDIR     where the consumer build tree goes

set -Eeuo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../lib/common.sh"
enable_error_trap

usage() {
    echo "Usage: $0 <install-prefix> [build-type]"
    exit 1
}

if [[ $# -lt 1 || "$1" == "-h" || "$1" == "--help" ]]; then
    usage
fi
INSTALL_PREFIX="$1"
BUILD_TYPE="${2:-Release}"

# Native tools on Windows need C:/... paths, not the /c/... paths Git Bash prints.
native_path() {
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -m "$1"
    else
        printf '%s' "$1"
    fi
}

# Git Bash PATH lookup is reliable with /d/... entries; native_path is for CMake and MSVC.
unix_path() {
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -u "$1"
    else
        printf '%s' "$1"
    fi
}

is_windows() {
    case "$(uname -s)" in
        MINGW* | MSYS* | CYGWIN*) return 0 ;;
    esac
    [[ "${OS:-}" == "Windows_NT" ]]
}

INSTALL_PREFIX="$(native_path "$INSTALL_PREFIX")"
SOURCE_ROOT="$(native_path "$PROJECT_ROOT")"

if [[ ! -d "$INSTALL_PREFIX/lib/cmake/VneIo" ]]; then
    die "No VneIo package under ${INSTALL_PREFIX}/lib/cmake/VneIo"
fi

PREFIX_PATH="$INSTALL_PREFIX"
if [[ -n "${VNEIO_EXTRA_PREFIX_PATH:-}" ]]; then
    PREFIX_PATH="${INSTALL_PREFIX};${VNEIO_EXTRA_PREFIX_PATH}"
fi
BUILD_OUT="$(native_path "${RUNNER_TEMP:-${TMPDIR:-/tmp}}")/vneio-consumer-$$"
rm -rf "$BUILD_OUT"

# MSVC leaves MSBuild nodes and mspdbsrv.exe alive after the consumer build. Those
# processes keep the GitHub Actions step open after CMake has already finished.
if is_windows; then
    export MSBUILDDISABLENODEREUSE=1
fi

log_info "Configuring the package consumer against ${INSTALL_PREFIX}"
cmake -S "$SOURCE_ROOT/ci/package_consumer" -B "$BUILD_OUT" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_PREFIX_PATH="$PREFIX_PATH" \
    -DVNEIO_TESTDATA_DIR="$SOURCE_ROOT/testdata"
log_info "Building the package consumer"
cmake --build "$BUILD_OUT" --config "$BUILD_TYPE" --parallel

# Windows resolves DLLs from the executable directory first, then PATH.
# Linux and macOS find them through the installed RUNPATH/rpath.
if is_windows; then
    exe=""
    for cand in \
        "$BUILD_OUT/vneio_consumer.exe" \
        "$BUILD_OUT/${BUILD_TYPE}/vneio_consumer.exe" \
        "$BUILD_OUT/Release/vneio_consumer.exe" \
        "$BUILD_OUT/Debug/vneio_consumer.exe"
    do
        if [[ -f "$cand" ]]; then
            exe="$cand"
            break
        fi
    done
    if [[ -z "$exe" ]]; then
        die "Consumer executable not found under ${BUILD_OUT}"
    fi
    exe_dir="$(dirname "$exe")"
    shopt -s nullglob
    for dll in "$INSTALL_PREFIX/bin/"*.dll "$INSTALL_PREFIX/lib/"*.dll; do
        cp -f "$dll" "$exe_dir/"
    done
    shopt -u nullglob
    export PATH="$(unix_path "$INSTALL_PREFIX")/bin:${PATH}"
fi

log_info "Running the package consumer"
(
    cd "$BUILD_OUT"
    ctest -C "$BUILD_TYPE" --output-on-failure --timeout 120 --no-tests=error
)
# Leave the Windows temp tree in place: a leftover MSVC process can lock those files,
# and a blocking delete would stall the CI step. The runner discards RUNNER_TEMP.
if ! is_windows; then
    rm -rf "$BUILD_OUT"
fi
log_ok "verify_vneio_package: OK"

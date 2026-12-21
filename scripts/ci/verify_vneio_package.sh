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

if [[ ! -d "$INSTALL_PREFIX/lib/cmake/VneIo" ]]; then
    die "No VneIo package under ${INSTALL_PREFIX}/lib/cmake/VneIo"
fi

# Native tools on Windows need C:/... paths, not the /c/... paths Git Bash prints.
native_path() {
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -m "$1"
    else
        printf '%s' "$1"
    fi
}
INSTALL_PREFIX="$(native_path "$INSTALL_PREFIX")"
SOURCE_ROOT="$(native_path "$PROJECT_ROOT")"

PREFIX_PATH="$INSTALL_PREFIX"
if [[ -n "${VNEIO_EXTRA_PREFIX_PATH:-}" ]]; then
    PREFIX_PATH="${INSTALL_PREFIX};${VNEIO_EXTRA_PREFIX_PATH}"
fi
BUILD_OUT="$(native_path "${RUNNER_TEMP:-${TMPDIR:-/tmp}}")/vneio-consumer-$$"
rm -rf "$BUILD_OUT"

log_info "Configuring the package consumer against ${INSTALL_PREFIX}"
cmake -S "$SOURCE_ROOT/ci/package_consumer" -B "$BUILD_OUT" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_PREFIX_PATH="$PREFIX_PATH" \
    -DVNEIO_TESTDATA_DIR="$SOURCE_ROOT/testdata"
cmake --build "$BUILD_OUT" --config "$BUILD_TYPE"

# Windows resolves DLLs through PATH; Linux and macOS find them through the installed RUNPATH/rpath.
case "$(uname -s)" in
    MINGW* | MSYS* | CYGWIN*) export PATH="${INSTALL_PREFIX}/bin:${PATH}" ;;
esac

(
    cd "$BUILD_OUT"
    ctest -C "$BUILD_TYPE" --output-on-failure
)
rm -rf "$BUILD_OUT"
log_ok "verify_vneio_package: OK"

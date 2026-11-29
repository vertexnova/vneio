#!/usr/bin/env bash
# ==============================================================================
# Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
# Licensed under the Apache License, Version 2.0 (the "License")
#
# Author:    Ajeet Singh Yadav
# Created:   November 2026
#
# Autodoc:   yes
# ==============================================================================
#
# Fails if a VneIo source file tests the preprocessor (#if / #ifdef / #ifndef / #elif).
#
# Build options and platforms are handled by CMake choosing which files to compile
# (for example compression_zlib.cpp vs compression_none.cpp). The one allowed exception is
# include/vertexnova/io/export.h, which picks the DLL linkage attribute.
#
# Usage: scripts/check_no_ifdef.sh [repo_root]

set -euo pipefail

root="${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
allowed="include/vertexnova/io/export.h"

cd "$root"
hits="$(grep -rnE '^[[:space:]]*#[[:space:]]*(if|ifdef|ifndef|elif)\b' \
    --include='*.h' --include='*.hpp' --include='*.cpp' --include='*.mm' --include='*.in' \
    include src tests examples cmake/version.h.in 2>/dev/null | grep -v "^${allowed}:" || true)"

if [[ -n "$hits" ]]; then
    echo "Preprocessor conditionals found (move the choice to CMake by compiling different files):"
    echo "$hits"
    exit 1
fi
echo "OK: no preprocessor conditionals outside ${allowed}"

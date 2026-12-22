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
# Source hygiene checks that CI runs before building. Exits non-zero if any fails.
#
#   1. No preprocessor conditionals (#if, #ifdef, #ifndef, #elif) in include/, src/, tests/ or examples/.
#      Build options and platforms are handled by CMake compiling different files (for example
#      compression_zlib.cpp or compression_null.cpp). The one exception is include/vertexnova/io/export.h,
#      which picks the DLL linkage attribute.
#   2. Every C++ file has the standard banner (copyright, license, Author, Created, Autodoc, single-line
#      close) and a @file doc block. Same format as vnegfx.
#   3. Authored text is plain ASCII (see vneskills plain-ascii-authoring). Test data, diagrams' PNGs,
#      vendored code under deps/ and the generated CHANGELOG.md are exempt.
#   4. One anonymous namespace per .cpp/.mm, at the top: before any named namespace and before the first test.
#   5. Every shell script under scripts/ parses (bash -n).
#
# Usage: scripts/ci/check_sources.sh [repo_root]

set -Eeuo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../lib/common.sh"
enable_error_trap

root="${1:-$PROJECT_ROOT}"
cd "$root"
status=0

# 1. Preprocessor conditionals ----------------------------------------------------------------------------
allowed="include/vertexnova/io/export.h"
hits="$(grep -rnE '^[[:space:]]*#[[:space:]]*(if|ifdef|ifndef|elif)([^[:alnum:]_]|$)' \
    --include='*.h' --include='*.hpp' --include='*.cpp' --include='*.mm' --include='*.in' \
    include src tests examples cmake/version.h.in 2>/dev/null | grep -v "^${allowed}:" || true)"
if [[ -n "$hits" ]]; then
    echo "FAIL: preprocessor conditionals (move the choice to CMake by compiling different files):"
    echo "$hits"
    status=1
fi

# 2. Banners ----------------------------------------------------------------------------------------------
while IFS= read -r -d '' f; do
    problems=()
    grep -q '^ \* Copyright (c) [0-9]\{4\} Ajeet Singh Yadav\. All rights reserved\.$' "$f" || problems+=("copyright line")
    grep -q '^ \* Licensed under the Apache License, Version 2\.0 (the "License")$' "$f" || problems+=("license line")
    grep -q '^ \* Author:    Ajeet Singh Yadav$' "$f" || problems+=("Author")
    grep -q '^ \* Created:   [A-Z][a-z]* [0-9]\{4\}$' "$f" || problems+=("Created")
    grep -q '^ \* Autodoc:   yes$' "$f" || problems+=("Autodoc")
    grep -q '^ \* -\{70\} \*/$' "$f" || problems+=("single-line banner close")
    grep -q '^ \* @file ' "$f" || problems+=("@file block")
    if ((${#problems[@]})); then
        echo "FAIL: $f is missing: ${problems[*]}"
        status=1
    fi
done < <(find include src tests examples ci \( -name '*.h' -o -name '*.cpp' -o -name '*.mm' \) -print0)

# 3. Plain ASCII ------------------------------------------------------------------------------------------
# LC_ALL=C makes every byte above 127 a non-printable character for grep.
ascii_hits="$(git ls-files -co --exclude-standard include src tests examples ci scripts cmake/*.in cmake/*.cmake cmake/README.md CMakeLists.txt README.md \
    CONTRIBUTING.md CODING_GUIDELINES.md docs .github testdata/*/README.md deps/external/*/README.md 2>/dev/null \
    | grep -v -E '\.(png|ttf|mp4|nrrd|mhd|mha|raw|zraw|tar|gz|stl|ply|usd|json)$|\.bin-gz$' \
    | while IFS= read -r f; do
        [[ -f "$f" ]] && LC_ALL=C grep -nH '[^[:print:][:space:]]' "$f" || true
    done)"
if [[ -n "$ascii_hits" ]]; then
    echo "FAIL: non-ASCII characters in authored text (use plain ASCII punctuation):"
    echo "$ascii_hits" | head -20
    status=1
fi

# 4. One anonymous namespace per file, at the top, before any named namespace ----------------------------
while IFS= read -r -d '' f; do
    count="$(grep -c '^namespace {' "$f" || true)"
    first_anon="$(grep -n '^namespace {' "$f" | head -1 | cut -d: -f1 || true)"
    first_named="$(grep -n '^namespace [A-Za-z_][A-Za-z_:]* {' "$f" | head -1 | cut -d: -f1 || true)"
    first_test="$(grep -nE '^TEST(_F|_P)?\(' "$f" | head -1 | cut -d: -f1 || true)"
    if ((count > 1)); then
        echo "FAIL: $f has $count anonymous namespaces (merge them into one at the top)"
        status=1
    elif ((count == 1)) && [[ -n "$first_named" ]] && ((first_anon > first_named)); then
        echo "FAIL: $f: the anonymous namespace must come before the named namespace"
        status=1
    elif ((count == 1)) && [[ -n "$first_test" ]] && ((first_anon > first_test)); then
        echo "FAIL: $f: the anonymous namespace must come before the first test"
        status=1
    fi
done < <(find src tests examples ci \( -name '*.cpp' -o -name '*.mm' \) -print0)

# 5. Shell scripts parse ---------------------------------------------------------------------------------
while IFS= read -r -d '' f; do
    if ! err="$(bash -n "$f" 2>&1)"; then
        echo "FAIL: $f does not parse: $err"
        status=1
    fi
done < <(find scripts -name '*.sh' -print0)

if ((status == 0)); then
    log_ok "no preprocessor conditionals, standard banners, one anonymous namespace per file, ASCII-only text, scripts parse"
fi
exit $status

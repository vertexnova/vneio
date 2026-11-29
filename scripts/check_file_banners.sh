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
# Fails if a VneIo C++ file lacks the standard banner (copyright, license, Author, Created, Autodoc,
# single-line close) or its @file doc block. Same format as vnegfx.
#
# Usage: scripts/check_file_banners.sh [repo_root]

set -euo pipefail

root="${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
cd "$root"

status=0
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
        echo "$f: missing ${problems[*]}"
        status=1
    fi
done < <(find include src tests examples ci \( -name '*.h' -o -name '*.cpp' -o -name '*.mm' \) -print0)

if ((status == 0)); then
    echo "OK: all C++ files have the standard banner"
fi
exit $status

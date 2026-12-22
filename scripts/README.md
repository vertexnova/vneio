# VneIo Scripts

Build scripts for Linux, macOS, iOS, visionOS, Android, Windows, and WebAssembly, plus
formatting, source-hygiene and documentation helpers. Every bash and Python script prints its
full option list with `-h`.

## Layout

| Path | Contents |
|------|----------|
| `scripts/` | Platform builds (`build_*.sh` / `.py`), `format.sh` + `clang_formatter.py` |
| `scripts/lib/` | Shared bash helpers (`common.sh`): logging, option parsing, CMake and Xcode steps |
| `scripts/ci/` | CI helpers: source checks, install-tree verification, release artifact slug |
| `scripts/tools/` | Docs generation, test-fixture generator |

Day-to-day entry points (platform builds and formatting) stay at `scripts/` so the commands
stay short. Everything else is grouped by role.

Scripts work from any directory: bash scripts find the repository root through
`lib/common.sh`, Python scripts from their own location. They match the layout used by
[vnelogging](https://github.com/vertexnova/vnelogging).

---

## Formatting

### `format.sh` / `clang_formatter.py`

```bash
./scripts/format.sh            # reformat everything in place
./scripts/format.sh --check    # check only; exit 1 when a file needs formatting (what CI runs)
```

`format.sh` runs `clang_formatter.py all`, which formats C/C++ under `src/`, `include/`,
`tests/`, `examples/` and `ci/` (the same directories as the CI format gate) with the repository
[`.clang-format`](../.clang-format).

The formatter must be **clang-format 17**: other versions, including Apple's own 17.0.0 build,
format a few constructs differently from the 17.0.6 that CI uses. The script looks for
`clang-format-17`, then Homebrew `llvm@17` and the Debian/Ubuntu LLVM 17 paths (or the binary
named in `CLANG_FORMAT`), and warns when it falls back to another version. On macOS install it
with `brew install llvm@17`.

```bash
python3 scripts/clang_formatter.py src
python3 scripts/clang_formatter.py --file src/vertexnova/io/asset_io.cpp
python3 scripts/clang_formatter.py all --dry-run --verbose
```

---

## Build Scripts

All bash build scripts share these options:

| Option | Meaning |
|--------|---------|
| `-t <type>` | Build type: `Debug`, `Release`, `RelWithDebInfo`, `MinSizeRel` |
| `-a <action>` | `configure`, `build`, `configure_and_build`, `test` (Apple scripts add `xcode`, `xcode_build`) |
| `-l <lib>` | `static` (default, same as CMake) or `shared` |
| `-j <n>` | Parallel jobs (default 10) |
| `-clean` | Remove the build directory first |
| `-interactive` | Pick the options from a menu |
| `--dev` | Tests + examples (`build_wasm.sh`: needs `--no-tests`, see below) |
| `--with-tests`, `--with-examples` | Turn one of them on (`build_wasm.sh` rejects `--with-tests` and `-a test`; `build_ios.sh` does too) |
| `--no-tests`, `--no-examples` | Turn one of them off (wins over `--dev`) |
| `--library-only` | No tests and no examples |
| `--no-mesh` | Skip the mesh component (no Assimp) |
| `--with-video` | Build the video component (backend chosen by CMake) |
| `--ffmpeg-root DIR` | `build_windows.py` only: FFmpeg install for the video component (implies `--with-video`) |
| `--with-usd` | USD import (needs mesh and network at first configure) |
| `-D<var>=<val>` | Any other CMake cache entry, e.g. `-DVNEIO_BUILD_FONT=OFF` or `-DFFMPEG_ROOT=/opt/ffmpeg` |
| `-h` | Help (exit 0); a bad option prints the help and exits 1 |

Use `-clean` after toggling test or example flags, because CMake caches them.

The scripts always pass `-DVNEIO_DEV=OFF` and `-DVNEIO_CI=OFF` together with explicit
`-DVNEIO_BUILD_TESTS` / `-DVNEIO_BUILD_EXAMPLES`, so `--no-tests`, `--no-examples` and
`--library-only` take effect (the top-level `VNEIO_DEV=ON` default would otherwise force both
back on). The flags live in `vneio_cmake_flags` in [`lib/common.sh`](lib/common.sh) and in
`build_windows.py`, so a new CMake option is added in one place.

Build directories are `build/<lib_type>/<build_type>/build-<platform>-<compiler>-<version>/`
(for example `build/static/Debug/build-macos-clang-17.0.0/`), the same layout CI uses.

### Linux (`build_linux.sh`)

```bash
./scripts/build_linux.sh -t Debug -a configure_and_build --dev
./scripts/build_linux.sh -c clang -l shared -j 20 -t Release --with-examples
./scripts/build_linux.sh -t Release --with-video          # FFmpeg when found, else Null backend
./scripts/build_linux.sh -interactive
```

Tests and examples are on by default. Extra options: `-c gcc|clang`, `-interactive`.

### macOS (`build_macos.sh`)

```bash
./scripts/build_macos.sh -t Debug -a configure_and_build --dev
./scripts/build_macos.sh -t Release -a test --with-tests --no-examples
./scripts/build_macos.sh -t Release --library-only
./scripts/build_macos.sh -xcode-only -t Debug -clean       # Xcode project in xcode-macos-...
```

Command-line builds omit tests and examples unless `--dev`, `--with-tests`, or
`--with-examples` is given; `-xcode` / `-xcode-only` turn both on unless `--library-only` is
passed. Video uses AVFoundation here.

### iOS (`build_ios.sh`) and visionOS (`build_visionos.sh`)

```bash
./scripts/build_ios.sh -xcode-only -t Debug
./scripts/build_ios.sh -t Release -device -deployment-target 15.0
./scripts/build_visionos.sh -device -deployment-target 1.0 --library-only
```

Xcode generator. Extra options: `-simulator` (default) / `-device`, `-deployment-target`,
`-xcode`, `-xcode-only`. visionOS needs the `xros` / `xrsimulator` SDKs.

### Android (`build_android.sh`)

```bash
./scripts/build_android.sh -t Release -abi arm64-v8a -api 24
./scripts/build_android.sh -t Debug -abi x86_64 -l shared --with-tests
```

Library-only NDK build (no Gradle/APK scaffolding). Finds the NDK through `ANDROID_NDK_ROOT`,
`ANDROID_NDK_HOME` or `ANDROID_HOME`.

### WebAssembly (`build_wasm.sh`)

```bash
source /path/to/emsdk/emsdk_env.sh
./scripts/build_wasm.sh -t Release
./scripts/build_wasm.sh -t Release --with-video            # HTML video element backend
```

Needs an activated Emscripten SDK. The library type is forced to static, and the mesh component
is off by default (Assimp does not build for wasm; `--with-mesh` overrides). Runnable tests are
not supported: `--with-tests`, `-a test` and `--dev` without `--no-tests` are rejected, so use
`--dev --no-tests` (or `--with-examples`) for a development build. Output:
`build/wasm/static/<type>/`. Replaces the old `build_web.sh`.

### Windows (`build_windows.sh` / `build_windows.py`)

```bash
# From a Visual Studio Developer shell / Git Bash with cl on PATH:
./scripts/build_windows.sh -t Release -a configure_and_build --with-tests
python scripts/build_windows.py -t Debug --dev
python scripts/build_windows.py -t Release -D VNEIO_BUILD_FONT=OFF
# Video (files + DirectShow cameras) with an FFmpeg shared build, e.g. an LGPL "win64-lgpl-shared" zip:
python scripts/build_windows.py -t Release --dev -l shared --ffmpeg-root C:/ffmpeg/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1
```

`--ffmpeg-root DIR` points CMake at an FFmpeg install with `bin/`, `include/` and `lib/` and implies
`--with-video`. The FFmpeg DLLs are copied next to `TestVneIo.exe` and the examples after each build, and
installed with vneio, so nothing needs FFmpeg on `PATH`.

Does not hardcode a Visual Studio year: CMake picks the newest installed Visual Studio, and
a non-VS `CMAKE_GENERATOR` is cleared when passing `-A x64`. The Python script also accepts
`-DVAR=VALUE` attached. The old `build_windows.ps1` is gone; the other two cover the same ground.

---

## CI helpers (`scripts/ci/`)

| Script | Purpose |
|--------|---------|
| `check_sources.sh` | Source hygiene gate (see below) |
| `verify_vneio_package.sh` | Installed-package smoke test |
| `artifact_detail.sh` | Release tarball name suffix |

### `check_sources.sh`

```bash
bash scripts/ci/check_sources.sh
```

Fails when:

1. a header or source under `include/`, `src/`, `tests/` or `examples/` has a preprocessor
   conditional (`#if`, `#ifdef`, `#ifndef`, `#elif`); CMake chooses which files compile.
   `include/vertexnova/io/export.h` is the one exception;
2. a C++ file lacks the standard banner (copyright, license, Author, Created, Autodoc,
   single-line close) or its `@file` block;
3. authored text contains non-ASCII characters;
4. a `.cpp` / `.mm` file has more than one anonymous namespace, or one after the named
   namespace;
5. a shell script under `scripts/` does not parse.

### `verify_vneio_package.sh`

Configures, builds and runs [`ci/package_consumer`](../ci/package_consumer) against an install
prefix, using `find_package(VneIo CONFIG)`:

```bash
# the directory is the one the platform script prints: build/<lib>/<type>/build-<platform>-<compiler>-<version>
cmake --install build/static/Release/build-macos-clang-17.0.0 --prefix /tmp/vneio-prefix
bash scripts/ci/verify_vneio_package.sh /tmp/vneio-prefix Release
```

`VNEIO_EXTRA_PREFIX_PATH` adds more `CMAKE_PREFIX_PATH` entries (CI passes the Homebrew prefix
on macOS). On Windows the script copies the installed DLLs next to the consumer executable and
adds `<prefix>/bin` to `PATH` so the DLLs are found. The consumer test fails after 120 seconds.

### `artifact_detail.sh`

Computes `ARTIFACT_DETAIL=<slug>` for release tarball names (also writes to `GITHUB_ENV` when
set):

```bash
./scripts/ci/artifact_detail.sh macos
./scripts/ci/artifact_detail.sh windows build/shared/Release/build-windows-cl-19.50.35722   # names the VS that CMake used
ANDROID_PLATFORM=android-24 ./scripts/ci/artifact_detail.sh android
```

The Windows slug comes from the build directory's `CMAKE_GENERATOR` (`vs2026-x64`), so it
tracks whichever Visual Studio the runner has.

---

## Tools (`scripts/tools/`)

### `generate-docs.sh`

```bash
./scripts/tools/generate-docs.sh           # API docs + link check + coverage heuristic
./scripts/tools/generate-docs.sh --api-only
./scripts/tools/generate-docs.sh --validate
```

Configures `build/docs` with `-DVNEIO_BUILD_DOCS=ON` and builds the `vneio_doc_doxygen` target;
the HTML lands in `build/docs/docs/html/index.html`. Needs Doxygen (Graphviz `dot` is optional).
Link checking needs `markdown-link-check` and is skipped without it.

### `make_volume_archive_fixtures.py`

```bash
python3 scripts/tools/make_volume_archive_fixtures.py
```

Rewrites the small tar-slice and gzip-flat volume fixtures under
`testdata/volumes/archives/`. The output is deterministic, so a clean `git status` afterwards
means the committed fixtures are current.

## Prerequisites

- CMake 3.16+, a C++20 compiler
- Submodules: `git submodule update --init --recursive`
- clang-format 17 for formatting; Doxygen for the API docs

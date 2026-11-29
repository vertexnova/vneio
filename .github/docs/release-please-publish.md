# Release workflow: prebuilt artifacts (`release-please.yml`)

This document describes how the **Release / publish** job names tarballs, what each install tree contains, and how to debug common CI failures. The workflow file keeps a short copyright header only; details live here.

## Artifact naming

Published files:

`vneio-v{VERSION}-{matrix.platform}-{ARTIFACT_DETAIL}.tar.gz`

`matrix.platform` is one of: `linux-gcc`, `macos`, `windows`, `web-emscripten`, `android`.

`ARTIFACT_DETAIL` is computed in the **Compute artifact detail suffix** step by [`scripts/ci/artifact_detail.sh`](../../scripts/ci/artifact_detail.sh) (run it locally to see the slug for your machine). iOS is built and tested in `ci.yml` but not released; Apple releases are macOS only.

**Normalization:** Any field that is empty or the literal **`unknown`** (case-insensitive) is **left out** of the suffix - the workflow does **not** embed the token `unknown` in filenames. That includes **`VERSION_ID`**, **`uname -m`**, **GCC version**, **NDK revision**, and **macOS / Xcode** segments where applicable. If **`uname -m`** is missing, the trailing `-{arch}` piece is omitted (with a notice). If both **GCC** and **`VERSION_ID`** are unusable on Linux, the fallback prefix is `linux-gcc` before any arch suffix.

| Platform         | `ARTIFACT_DETAIL` rule |
|------------------|------------------------|
| **linux-gcc**    | Typically `ubuntu{VERSION_ID}-gcc{gcc -dumpfullversion}-{uname -m}` with dots preserved on Ubuntu/GCC strings. If **`VERSION_ID`** is missing or `unknown`, the `ubuntu{...}` segment is dropped (`gcc{...}-{arch}` or `linux-gcc-{arch}` / `linux-gcc` if needed). If GCC is missing, `ubuntu{VERSION_ID}-{arch}` or `ubuntu{VERSION_ID}`; notices as above. |
| **macos**        | Typically `macos{productVersion}-xcode{xcodeVersion}-{uname -m}` with dots preserved. If **product version** is missing or `unknown`, that segment is omitted (e.g. `macos-xcode{...}-{arch}`). If Xcode does not parse, the `xcode{...}` segment is omitted. Trailing `{arch}` follows the same rules as other platforms. |
| **windows**      | `vs{year}-x64`, read from `CMAKE_GENERATOR` in the build directory's `CMakeCache.txt` (`Visual Studio 18 2026` gives `vs2026-x64`), so it follows whichever Visual Studio the runner has. The job errors if the year cannot be read. |
| **web-emscripten** | `emcc{emcc -dumpversion}-{uname -m}` when both parse; the job errors if the Emscripten version is missing or `unknown`. Built **static** (`build/static/Release`): an Emscripten shared library is a wasm side module (`.so`) that applications cannot link. |
| **android**      | `android{API}-ndk{NDK Pkg.Revision}-arm64v8a` with **NDK revision dots preserved**, or `android{API}-arm64v8a` if NDK revision cannot be read. **{API}** is the numeric suffix of **`matrix.android_platform`** (e.g. `android-24` -> `24`), the same string passed to **`-DANDROID_PLATFORM`** in **Configure CMake (Android)**. |

Examples (runner-dependent; version segments keep **dots** as reported by the OS/tooling):

- `vneio-v1.2.3-linux-gcc-ubuntu22.04-gcc13.2.0-x86_64.tar.gz`
- `vneio-v1.2.3-macos-macos14.2.1-xcode26.0-arm64.tar.gz`
- `vneio-v1.2.3-macos-macos14.2-xcode26.0-arm64.tar.gz` (two-part macOS product version)
- `vneio-v1.2.3-macos-xcode26.0-arm64.tar.gz` (when `sw_vers` did not yield a usable product version)
- `vneio-v1.2.3-android-android24-ndk27.2.12479018-arm64v8a.tar.gz`

## Install tree layout

After `cmake --install` into the staging prefix:

- `include/`, `lib/` (and `bin/` on Windows)
- `LICENSE`, `CHANGELOG.md` when present in the repo root
- `lib/cmake/VneIo` and `lib/cmake/VneLogging` (the package is consumed with `find_package(VneIo)` and ships its VneLogging dependency)
- Web: static libraries (`.a`) under the prefix

## Troubleshooting

### Web: `expected some of .wasm / .a / .js under install/`

The install step found only `libvneio_*.so`. That happens when the web job is configured with `-DVNEIO_LIB_TYPE=shared`: Emscripten then builds side modules. The `web-emscripten` row therefore uses `build/static/Release` and `-DVNEIO_LIB_TYPE=static`; keep the two in step.

### Xcode / artifact suffix errors (macOS)

The **Compute artifact detail suffix** step runs `xcodebuild -version`. If Xcode is missing or `DEVELOPER_DIR` is broken, the `xcode{...}` segment is omitted; read the notice in that step's log.

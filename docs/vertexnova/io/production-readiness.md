# vneio - Production readiness plan

Status: audit of `vneio` 1.7.0, November 2026. **P0 is implemented** (all loaders, including tar-slice and
gzip-flat); P1 onward is tracked below. Test suite: 53 -> 123 tests, all passing on macOS (Debug).

**Goal:** vneio becomes the single, safe place where every VertexNova library and sample reads
and writes files. Today it is solid for well-formed inputs but has confirmed failures on real-world
and hostile inputs, and I/O code is duplicated across vnegfx, vnerhi and vnexr.

## 1. Where it stands

| Area | State |
|---|---|
| Build | Clean Debug build on macOS (Apple clang). |
| Tests | 53 gtest cases, all pass. CI covers Linux GCC/Clang (shared + static), macOS, Windows, a Linux ASan/UBSan job and coverage. CodeQL runs. |
| Third-party | Assimp 6.0.4, stb_image 2.30, NrrdIO, zlib. All current. |
| Packaging | `install(EXPORT VneIoTargets)` present. A `find_package` consumer test is missing. |
| Fuzzing | None. |
| Local ASan on macOS | The ASan runtime deadlocks at process start (inside `__asan::InitializeShadowMemory`, before `main`) with this Xcode/macOS combination. Toolchain issue, not vneio. Use the Linux ASan CI job. |

## 2. Confirmed defects (reproduced)

Each was reproduced with a small program linked against the Debug build.

| ID | Defect | Repro | Impact |
|---|---|---|---|
| **D1** (done) | MetaImage header parsing expects a blank line after `ElementDataFile`. Standard MetaImage (ITK, SimpleITK, 3D Slicer) has none: the data starts right after the `ElementDataFile` line. | Standard `.mhd` + `.raw` -> `Header not terminated with blank line`. Standard `.mha` -> wrong data offset, `short read`. | Real CT files in `.mhd`/`.mha` do not load. All fixtures in `testdata/` and `tests/image/volume_test.cpp` add the non-standard blank line, which hid this. |
| **D2** (done) | `DimSize` product overflows / is unbounded; `std::vector::resize` throws `std::length_error`, which escapes the loader. | 100-byte `.mha` declaring `2000000000^3` doubles -> process terminates with uncaught exception. | Any caller crashes on a malicious or corrupt file. Breaks the "no exceptions, `LoadResult`" contract. |
| **D3** (done) | The voxel buffer is allocated before checking that the file holds that many bytes. | 100-byte `.mha` declaring `1024x1024x512` uchar -> 512 MB resident before failing. | Memory exhaustion from tiny files. |
| **D4** (done) | `ElementDataFile` is joined to the header's folder without validation; `..` segments and absolute paths are followed. | `ElementDataFile = ../../../../etc/hosts` -> loads `/etc/hosts` as voxel data. | Reads arbitrary files the process can access. Matters for any service or tool that opens user-supplied files. |

## 3. Review findings (not yet reproduced)

| ID | Finding | Priority |
|---|---|---|
| R1 (partly done) | **Not reproducible with OBJ**: Assimp's own OBJ importer already rejects an out-of-range face index, so the tests pass without vneio's check too. Added anyway as defense in depth (`aiProcess_ValidateDataStructure`, per-index and material-index checks). Unverified for PLY/STL/glTF. Original finding: `AssimpLoader` copies face indices without checking `index < mNumVertices`, and does not use `aiProcess_ValidateDataStructure`. A malformed mesh can produce out-of-range indices that consumers (GPU upload, mass properties) read past the vertex buffer. `mMaterialIndex` is not checked either. | P0 |
| R2 (done) (NRRD) / partial (MetaImage) | `Volume` had no anatomical coordinate system. NRRD `space` (LPS vs RAS) and MetaImage `AnatomicalOrientation` are dropped, so the same scan can land in two different places with no way to tell. | P0 for medical use (vneusd M3 depends on it) |
| R3 | MetaImage details: `CompressedData = True` is not handled (gives a misleading short-read error instead of decompressing or refusing clearly); `ElementByteOrderMSB = true` (lower case) is read as false; a bad `ElementSpacing` is silently ignored and spacing <= 0 or NaN is not rejected; `HeaderSize`, `BinaryDataByteOrderMSB` (alias) and `ElementDataFile = LIST`/pattern forms are not supported. | P1 |
| R4 (done) | NrrdIO's `biff` error state is global; `NrrdLoader` now serialises loads with a mutex (tested with parallel loads). | P1 |
| R5 (partly (done)) | The global stb flip mutex is replaced by stb's thread-local flip flag (tested with concurrent loads of both orientations). `STBI_MAX_DIMENSIONS` is still the default (2^24), so a small PNG header can still request a large allocation. | P1 |
| R6 | Decompression and allocation limits are hard-coded (16 GB gzip cap) rather than set by the caller. | P1 |
| R7 | Tar slice loader parses slice numbers with `std::atoi` (undefined on overflow). | P2 |
| R8 | API inconsistency: types live in `vne::io`, `vne::image`, `vne::mesh`, `vne::dicom`; loaders expose both `bool load(...) + getLastError()` and `LoadResult<T>`. | P2 (do in 2.0) |
| R9 | No fuzz testing of any parser. | P1 |

## 4. Definition of "production ready"

1. **No crash, no hang, no unbounded allocation on any input.** Every loader takes `LoadLimits`
   (max bytes, max voxels/pixels/vertices, max decompressed size) with safe defaults; every
   size product is overflow-checked; no exception leaves the library.
2. **No file access outside what the caller allows.** Sidecar files (MetaImage data files, NRRD
   detached data, OBJ `.mtl`, textures) resolve under the source file's folder unless the caller
   opts in.
3. **Real-world fixtures.** Files written by ITK/SimpleITK, 3D Slicer, Blender, MeshLab and common
   robot URDF meshes, not only hand-written ones.
4. **Fuzzed.** libFuzzer harness per loader, run in CI on Linux; a seed corpus from the fixtures;
   no open findings.
5. **Thread safety documented and tested** (loaders independent per instance; registry read-only
   after setup).
6. **Medical correctness.** Volumes carry their anatomical coordinate system and full geometry;
   round-trip tests (load -> export -> load) keep geometry identical.
7. **Stable API.** One namespace scheme, `LoadResult<T>` only, semantic versioning, deprecations
   for one minor release before removal.
8. **Consumable.** `find_package(VneIo)` tested from a separate project; component targets so a
   consumer can link only what it needs.

## 5. Consolidation: I/O that should move into vneio

Status, "Landed" means it exists in vneio with tests; the consumer repositories have
**not** been changed (they adopt it by moving their vneio submodule pointer and deleting their copy).

| Code in other repos | vneio home | Status |
|---|---|---|
| vnegfx `samples/framework/video/` (FFmpeg, AVFoundation, Web, Null) | `vne::io::video`, component `vneio_video`, opt-in `VNEIO_BUILD_VIDEO` | **Landed.** Backends compile and pass on macOS (AVFoundation and FFmpeg) and compile under Emscripten. dshow/v4l2 camera files and live cameras are untested. |
| vnegfx `renderer/text/font_file.cpp`, `geometry/font/msdf_font_loader.cpp` (two substring-scanning JSON parsers) | `vne::io::font::loadMsdfAtlas` | **Landed**, now with `yOrigin`, kerning and validation. |
| vnexr `render/font_atlas.cpp` (stb_truetype) | `vne::io::font::bakeSdfAtlas` | **Landed.** Trusted fonts only. |
| Hand-written RGB to RGBA loops in five places | `Image::convertChannels`, `loadFromFile(..., desired_channels)` | **Landed.** |
| Volume range / auto-window / `.tar.gz` fallback / Stanford presets (vnegfx and vnerhi, twice each) | `volume_utils.h` | **Landed.** |
| Normal smoothing (vnerhi), material split (vnegfx, twice) | `mesh_utils.h` | **Landed.** |
| `vnegfx/.../volume_file.cpp`, `vnerhi/.../volume_data.cpp` hand-written volume loading | vneio volume loaders | Possible now (D1-D4 are fixed); consumers still to change. |
| `VNEFIB` fiber-tract format parsed three times (vnegfx, vnexr) | `vne::io::fiber` | Not started. |
| vnexr `obj_mesh.cpp`, `stl_mesh.cpp` | lightweight OBJ/STL loaders without Assimp | Not started. |
| Whole-file readers (shader files, Android assets, test data paths) | `vne::io::fs` | Not started. |

**Dependency rule.** vnerhi core must not pull in Assimp or FFmpeg just to read a file, so any future `vneio_fs`
must stay free of third-party dependencies.

## 6. Phases

| Phase | Scope | Release |
|---|---|---|
| **P0 Safety** | D1-D4, R1, R2, R7; real-world fixtures; tests that use standard files | next release |
| **P1 Hardening** | R3-R6, R9 (fuzz harnesses + CI job); thread-safety tests | after P0 |
| **P2 New components** | `font` and `video` (opt-in): landed. Then `vneio_fs`, lightweight STL/OBJ, `fiber` | following releases |
| **P3 Migration** | One PR per consumer repo: vnerhi (fs, volume), vnegfx (video, fiber, font, volume), vnexr (meshes, fiber, font), vnetestbed (fs) | consumer releases |
| **P4 API 2.0** | R8: one namespace (`vne::io::image`, `vne::io::mesh`, ...), `LoadResult` only, deprecations removed | 2.0.0 (the `find_package` consumer test and package config already landed) |

## 7. P0 design note

The first P0 attempt added public `LoadLimits`, `LoadRequest::limits`, `LoadRequest::allow_external_paths`,
extra `load()` overloads, symlink resolution and a separate overflow helper. All of that was removed in favour of
the small design below: one size cap, one path rule, and checks done before any allocation.

## 8. P0 outcome (what actually happened)

Implemented on `fix/p0-safety`. Final design is deliberately small: **two tiny headers and no new public knobs.**

| Piece | What it is | Why |
|---|---|---|
| `common/safe_size.h` | `volumeByteCount(w, h, d, bytes_per_voxel, out)` and one constant `kMaxVolumeBytes` (4 GiB) | A header's dimensions are untrusted. One checked answer to "how many bytes?", asked before any allocation. Fixes D2, D3. |
| `common/referenced_path.h` | `resolveReferencedPath(source_file, name)`: the named file must be in the same folder as the file that names it, or below; no absolute path, no `..`. Textual check only. | `ElementDataFile` / NRRD `data file:` come from the file. Fixes D4. |
| `readHeaderThroughKey` in `binary_io.h` | MetaImage header ends at the `ElementDataFile` line, bounded to 1 MiB | Fixes D1. |
| `compression::inflateExact` | zlib or gzip stream to exactly the declared number of bytes | Output size is fixed by the (checked) header, so a compressed file cannot expand beyond it. |

What was removed from the first attempt because it was more than needed: public `LoadLimits`, `LoadRequest::limits`,
`LoadRequest::allow_external_paths`, the extra 4-argument `load()` overloads, symlink resolution, and a separate overflow
function. The size cap is one constant; a file whose data is stored uncompressed cannot demand more memory than the file
holds, because the loader compares the declared size with the real file size before allocating.

Behaviour notes (for the commit / PR description; the changelog is generated by release-please):

- **Standard MetaImage reads (D1).** Files written by older vneio (blank line after `ElementDataFile`) still load; the file
  size tells the two layouts apart. vneio now writes the standard layout. Known ambiguity: a standard file with exactly one
  extra trailing byte whose payload starts with `0x0A` is read one byte off (logged).
- **Compressed MetaImage (`CompressedData = True`, zlib) now loads**, inline or detached. This was needed for the repo's own
  `testdata/volumes/checkerboard/checkerboard.mhd`. Before the change such files failed (the compressed bytes were read as if raw).
- **NRRD** is checked with a header-only first pass (data skipped), then loaded. Detached `data file:` names follow the same path rule.
- **Orientation.** NRRD `space` (RAS, LAS, LPS, ScannerXYZ) is read and written back. MetaImage `AnatomicalOrientation` is
  stored as the raw 3-letter code and not converted; **vneusd must not assume a MetaImage is LPS or RAS.**
- **Smaller MetaImage changes:** `ElementSpacing` that is not finite or not > 0 is an error; `ElementByteOrderMSB` accepts
  `true`/`True`/`1` in any case, `BinaryDataByteOrderMSB` is an alias; `LIST` and printf-pattern data files fail clearly.
- **Error codes** are specific (`eInvalidDimensions`, `eDataTruncated`, `eDataCorrupt`, `ePathInvalid`, ...) through `LoadResult`
  for the MetaImage, NRRD and Assimp loaders.
- **R1 (Assimp indices):** not reproducible with OBJ, because Assimp's OBJ importer already rejects it. Added
  `aiProcess_ValidateDataStructure` and index/material checks as defense in depth; unverified for PLY/STL/glTF.
- **ABI:** `Volume` gained `space` and `anatomical_orientation`. Source compatible; shared-library users rebuild. Ships in
  the next release (1.8.0 was the USD release).
- **Tests:** 53 -> 123. The checkerboard volume (32^3 int16, stored as gzip NRRD and as zlib MetaImage) is used as real data:
  both files load to identical voxels, round-trip through both exporters, and broken copies (truncated, corrupted, wrong
  dimensions) are rejected. `testdata/volumes/checkerboard/` is currently untracked and must be committed with the change.
  `testdata/volumes/sphere/` holds 0-byte files and is not used.
- **Tar-slice and gzip-flat (R7 and friends):** sizes go through `volumeByteCount`; gzip-flat inflates straight into
  the declared size with `inflateExact` (the gzip trailer's size is only a hint); tar slice numbers use `std::from_chars`,
  only complete runs of slices are auto-detected, depth may not exceed the member count, every slice is checked before the
  volume is allocated, `.tar.gz` is decompressed once with a cap near `kMaxVolumeBytes`, the first slice number is detected
  (it used to stay at 1), and big-endian data is swapped for any multi-byte voxel type. Fixtures come from
  `scripts/make_volume_archive_fixtures.py` (deterministic) into `testdata/volumes/archives/`.
- **Elsewhere:** `inflateExact` requires the stream's end marker and checksum; `Image` raw construction and save do
  `size_t` math and refuse unknown formats; the OBJ exporter checks submesh ranges and indices before writing; Assimp,
  stb, tar and gzip-flat loads catch `bad_alloc` at the API boundary; a missing file reports `eFileNotFound`.
- **Not done in P0:** NrrdIO shared error state (R4); Linux and Windows not run locally; no local ASan (it hangs at
  startup on this macOS toolchain), so the Linux ASan CI job is the first sanitizer run of the new code.

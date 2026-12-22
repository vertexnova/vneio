# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.9.0](https://github.com/vertexnova/vneio/compare/v1.8.1...v1.9.0) (2026-12-22)


### Features

* **video:** add camera listing and selection APIs, Windows FFmpeg ru… ([#32](https://github.com/vertexnova/vneio/issues/32)) ([14b7856](https://github.com/vertexnova/vneio/commit/14b7856b152fb7a9651621a71b03c9fe76097f3f))


### Bug Fixes

* **io:** add safe `toSizeT` helper and harden loaders against platfor… ([#28](https://github.com/vertexnova/vneio/issues/28)) ([9d0d61c](https://github.com/vertexnova/vneio/commit/9d0d61cb3ae6c2b05299e509c0e4a9b71d8f4f79))
* **io:** handle signed slice suffixes in tar volumes and harden loaders/tests ([#31](https://github.com/vertexnova/vneio/issues/31)) ([5337ed1](https://github.com/vertexnova/vneio/commit/5337ed1373ffc697c38d506bec866c2324330a90))

## [1.8.1](https://github.com/vertexnova/vneio/compare/v1.8.0...v1.8.1) (2026-11-29)


### Bug Fixes

* **safety:** harden every volume/mesh loader against hostile input ([#25](https://github.com/vertexnova/vneio/issues/25)) ([7c211d1](https://github.com/vertexnova/vneio/commit/7c211d15a1ed97948d4a8b57c7e28fb25badcbc1))

## [1.8.0](https://github.com/vertexnova/vneio/compare/v1.7.0...v1.8.0) (2026-10-02)


### Features

* Enabled the USD ([#23](https://github.com/vertexnova/vneio/issues/23)) ([b579863](https://github.com/vertexnova/vneio/commit/b5798631e753d897f7ef0af942e3ad0a6e04edcc))

## [1.7.0](https://github.com/vertexnova/vneio/compare/v1.6.0...v1.7.0) (2026-07-18)


### Features

* Added tar file loader. ([#21](https://github.com/vertexnova/vneio/issues/21)) ([ee848b3](https://github.com/vertexnova/vneio/commit/ee848b376836db20f66326808a02d6e6a4b64a90))
* nrrdio updates. ([#22](https://github.com/vertexnova/vneio/issues/22)) ([510a5ab](https://github.com/vertexnova/vneio/commit/510a5aba16a8100626d8c56fe9f327a87ba15adb))


### Bug Fixes

* force PIC on NrrdIO OBJECT library for Emscripten pthreads builds ([ca1d3fa](https://github.com/vertexnova/vneio/commit/ca1d3fa04896b2b5a8433fcb4fa8e4cd96e16b01))

## [1.6.0](https://github.com/vertexnova/vneio/compare/v1.5.0...v1.6.0) (2026-06-13)


### Features

* Vne io zip folder utility ([#18](https://github.com/vertexnova/vneio/issues/18)) ([360f906](https://github.com/vertexnova/vneio/commit/360f906a937d62e64807e599031898be98384165))

## [1.5.0](https://github.com/vertexnova/vneio/compare/v1.4.2...v1.5.0) (2026-06-06)


### Features

* Add GLTF importer support in CMake configuration for Assimp ([#16](https://github.com/vertexnova/vneio/issues/16)) ([b322cef](https://github.com/vertexnova/vneio/commit/b322cef4ff0f296e05b3c6d010432bd4e40bc2cf))

## [1.4.2](https://github.com/vertexnova/vneio/compare/v1.4.1...v1.4.2) (2026-05-22)


### Bug Fixes

* Update vnelogging subproject commit reference ([#14](https://github.com/vertexnova/vneio/issues/14)) ([c77ddb9](https://github.com/vertexnova/vneio/commit/c77ddb935ec3679cd6c5444c01b389204bbdfc62))

## [1.4.1](https://github.com/vertexnova/vneio/compare/v1.4.0...v1.4.1) (2026-05-19)


### Bug Fixes

* Update subproject commits and improve internal dependency logging ([#12](https://github.com/vertexnova/vneio/issues/12)) ([12e165b](https://github.com/vertexnova/vneio/commit/12e165b990369e90099a12dc98705c6e1e9e5c40))

## [1.4.0](https://github.com/vertexnova/vneio/compare/v1.3.0...v1.4.0) (2026-04-05)


### Features

* Updating the vneio documents, examples documents. Reformating the copyright comments and minor other refactoring. ([#10](https://github.com/vertexnova/vneio/issues/10)) ([93d3133](https://github.com/vertexnova/vneio/commit/93d3133b5abb6430411ca43db2483432cad66cca))

## [1.3.0](https://github.com/vertexnova/vneio/compare/v1.2.0...v1.3.0) (2026-04-05)


### Features

* Enhanced image and mesh handling, add logs. ([#8](https://github.com/vertexnova/vneio/issues/8)) ([d8622a6](https://github.com/vertexnova/vneio/commit/d8622a6dbea29f3da0c1adec165c89fb8607967d))

## [1.2.0](https://github.com/vertexnova/vneio/compare/v1.1.1...v1.2.0) (2026-04-04)


### Features

* Updated release build for Android ([#6](https://github.com/vertexnova/vneio/issues/6)) ([2985395](https://github.com/vertexnova/vneio/commit/298539564dfa7aca65c8eb89164ada37d744ca0c))

## [1.1.1](https://github.com/vertexnova/vneio/compare/v1.1.0...v1.1.1) (2026-04-04)


### Bug Fixes

* Fixing the deploy build structure ([#4](https://github.com/vertexnova/vneio/issues/4)) ([0d3ff52](https://github.com/vertexnova/vneio/commit/0d3ff524b65ad1cc29d2246c88881c2dc283e046))

## [1.1.0](https://github.com/vertexnova/vneio/compare/v1.0.0...v1.1.0) (2026-04-04)


### Features

* Add initial project configuration and documentation files ([a678866](https://github.com/vertexnova/vneio/commit/a6788662436653cebfe7005333f7b9050f1574fe))
* Add reusable GitHub Actions workflow and export header for VneIo ([7de4077](https://github.com/vertexnova/vneio/commit/7de40777545a8a9ea23b095a396f81be9a82a795))
* Enhance AssetIO class with move semantics and delete copy operations ([868e09d](https://github.com/vertexnova/vneio/commit/868e09dab9763e080241fe6325982a489082ea51))
* Enhance README and release workflow for prebuilt binaries ([1e8a0b7](https://github.com/vertexnova/vneio/commit/1e8a0b798d9a4a00ec84b5f7c9738e57a0bada40))
* Include LICENSE and CHANGELOG.md in installation tarballs ([135ee96](https://github.com/vertexnova/vneio/commit/135ee96774df3a03cda536449f0547b047d4822f))
* Update build configurations and scripts for improved flexibility and clarity ([94c01f2](https://github.com/vertexnova/vneio/commit/94c01f2e20640779653ff49ca7ea62156afab109))
* Update build scripts for enhanced configuration and support ([833b750](https://github.com/vertexnova/vneio/commit/833b7508ba27efdb10585aed756f049c4b1cc93a))
* Update CMake configuration to include PLY importer in minimal Assimp build ([393e591](https://github.com/vertexnova/vneio/commit/393e59183ccc2acbc0a2da1f67c0c1e6869f7d01))
* Update configuration and path handling for test output ([76a9225](https://github.com/vertexnova/vneio/commit/76a922503a6a9d259e1f72a37d8aba4aa076977b))
* Update vneio to support shared lib, updated scripts, CI to follow vertexnova standard ([f2d315e](https://github.com/vertexnova/vneio/commit/f2d315ec6897aa95fa9c9e0ba206751e135c857d))
* Updated CI to run for linux, windows, macOS, iOS, android and web. Also, support for shared lib. ([f2d315e](https://github.com/vertexnova/vneio/commit/f2d315ec6897aa95fa9c9e0ba206751e135c857d))
* Updatefeat: CMake configuration to include PLY importer in minimal Assimp build ([12fcd16](https://github.com/vertexnova/vneio/commit/12fcd1681450c6ab3d49de6be7b213461afdf59f))


### Bug Fixes

* Improve CI workflow for formatting checks and branch deletion ([1d75429](https://github.com/vertexnova/vneio/commit/1d75429075d9ac2a35a709d0162ecc6da3cb2cf1))
* Refine artifact presence checks in release workflow ([1a1aa02](https://github.com/vertexnova/vneio/commit/1a1aa028cd021a15aab00d45f4152da2a194ec99))
* Update clang formatter usage in configuration and documentation ([7e4819e](https://github.com/vertexnova/vneio/commit/7e4819e9c55a9120284294f4af4fbc9a23a4920b))

## [1.0.0](https://github.com/vertexnova/vneio/releases/tag/v1.0.0) (2026-04-03)

### Added

- Initial changelog entry for VneIo (mesh and image I/O library); version aligned with `CMakeLists.txt` / `VERSION`.

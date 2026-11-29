# RapidJSON 1.1.0 (headers only)

Copied unmodified from Assimp's `contrib/rapidjson` (Assimp commit e0b52347c, the version pinned in
`deps/external/assimp`). Used by the font component to read msdf-atlas-gen JSON.

- License: MIT (plus BSD-licensed msinttypes headers); see [LICENSE.txt](LICENSE.txt).
- Only `include/` is vendored. VneIo adds it as a system include directory, so its warnings stay out of the build.
- Copied rather than taken from Assimp's tree because most CI jobs build against a system Assimp and delete
  `deps/external/assimp`.
- Parsing flags used by VneIo: UTF-8 validation on, comments / trailing commas / NaN / Infinity off (the defaults).
  VneIo limits input size and nesting depth itself before parsing.

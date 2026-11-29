# Font test data

Used by the font tests and examples. Both fonts are licensed under the SIL Open Font License 1.1
(see [OFL-1.1.txt](OFL-1.1.txt)); they are included only as test fixtures and are not sold on their own.

| File | What it is | Source |
|---|---|---|
| `Karla-Regular.ttf` | Font for the run-time SDF baker tests | Karla by Jonathan Pinhorn, https://fonts.google.com/specimen/Karla |
| `noto_sans_regular.json`, `noto_sans_regular.png` | Real msdf-atlas-gen output (type `mtsdf`, 1024 x 246, 95 ASCII glyphs) | Generated from Noto Sans Regular, Copyright 2012 Google Inc. (OFL 1.1), https://fonts.google.com/noto/specimen/Noto+Sans |

The atlas is the one VertexNova's renderer ships: plane bounds are stored y-down (`top` is the smaller
value), which VneIo keeps exactly as written.

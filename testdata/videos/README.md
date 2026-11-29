# Video test data

| File | What it is |
|---|---|
| `tiny_64x64_1s.mp4` | Synthetic, 64 x 64, 10 frames at 10 fps (1 s), H.264 baseline, no audio, 2.8 KB. Shows FFmpeg's `testsrc` pattern, which includes a running counter so every frame differs. |

Regenerate with FFmpeg (the content is generated, so there is nothing to license):

```sh
ffmpeg -f lavfi -i "testsrc=size=64x64:rate=10:duration=1" -pix_fmt yuv420p -c:v libx264 \
       -profile:v baseline -preset veryslow -crf 23 -movflags +faststart -an tiny_64x64_1s.mp4
```

| File | What it is |
|---|---|
| `tiny_64x64_1s_frame0.png` | The first frame of the clip decoded independently by the FFmpeg command line (`ffmpeg -i tiny_64x64_1s.mp4 -frames:v 1 tiny_64x64_1s_frame0.png`). The decode tests compare the backends' first frame with it, which catches swapped colour channels and flipped frames. |

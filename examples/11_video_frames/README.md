# Example 11 — video frames

Opens the 64 x 64, 10 fps test clip with the backend this build was configured with (AVFoundation on Apple, FFmpeg
elsewhere when found), polls frames for half a second and saves the first one as `video_first_frame.png` under
`VNEIO_TEST_OUTPUT_DIR`. Built only with `-DVNEIO_BUILD_VIDEO=ON`.

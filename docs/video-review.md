# Video backgrounds review

Review of `feature/video-backgrounds-benchmark` at `d95eb5f` against `main`
(`60395b6`), 22 December 2026. Line numbers refer to `d95eb5f`. Tick items
off as they are fixed, and delete this page once the list is empty.

The native, image, web and CIA checks passed on this commit. Video has only
been measured in the Azahar emulator, not on an original 3DS.

## Fix before merging

- [ ] **Converted videos repeat and skip frames** (`web/video.ts:57`).
  The converter seeks to `frame / rate`, exactly on a frame boundary, and
  rounding often selects the previous frame. With numbered 30 fps clips in
  Chromium, 41 of 120 WebM frames and 43 of 120 MP4 frames were wrong.
  Seeking to `Math.min((frame + 0.5) / rate, video.duration)` reduced that
  to 0 and 4. Convert existing `.ccv` files again after the fix. Add a
  browser test, because the worker test supplies pixels and never seeks.
- [ ] **An intro skip can show the start of the movie**
  (`source/graphics/Renderer.cpp:125`). `Music::start` resets the clock, so
  elapsed time stays at 0 until the decoder has seeked. The video follows
  it, discards its buffered frames and loads the opening ones. Show still
  artwork or request the skip target while `seekingIntro()` is true. Found
  by reading the code and not yet reproduced on a device.
- [ ] **The benchmark is visible to every player**
  (`source/core/Menu.cpp:89`, `source/core/Application.cpp:147`,
  `web/index.html`). [Console behaviour](console.md#video-benchmark-test-build-only)
  calls it test build only, but nothing restricts it. **START Test video**
  also appears for charts without an installed `.ccv` and leads to an error.
  Add a build flag or change the documentation.
- [ ] **Run the hardware comparison** on an original 3DS with the depth
  slider up. Follow the [video benchmark](console.md#video-benchmark-test-build-only)
  and use the result to confirm the default quality.

## Smaller issues

- [ ] **One slow seek discards the conversion** (`web/video.ts:71`). Every
  error, including a 15 second timeout near the end, is reported as
  "Unsupported video". Retry the seek and report timeouts separately.
- [ ] **Ending a benchmark can block the render loop**
  (`source/core/Benchmark.cpp:146`). `endBenchmark` joins the SD reader and
  music decoder without a timeout. Poll them, as `tryStop()` does elsewhere.
- [ ] **The size limit is checked late** (`web/worker.ts:217`). The 512 MiB
  video budget ignores audio and artwork, so a finished conversion can still
  be rejected when it is packed. Subtract the other files first.
- [ ] **Conversions delay uploads** (`web/transfers.ts:505`). Previews and
  transfers share one queue, so a queued or retried upload waits for any
  conversion already running.

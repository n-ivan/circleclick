# Console behavior

Closing the lid or suspending CircleClick from HOME pauses a chart, including
during its opening beats or the resume countdown. Return to the Pause menu
and choose Resume to start a fresh three-second countdown. Score, combo,
and playback position carry over. An in-progress chart load returns to the
library. A result screen stays on the result.

Release held buttons, sticks, and touch when you return. An unfinished
calibration or key binding closes, and any settings slider adjustment is saved
using the usual settings file and recovery path. Menu music resumes where
it left off when enabled. An existing pause or pause-settings screen stays open.

Wireless transfer stops when the app is suspended. Wait for Storage to refresh
before opening another session. Start Wireless transfer again to get a fresh
pairing code. If an upload was in progress, check the library for completed
songs before retrying.

An amber battery indicator appears at battery level 2 of 5. It turns red at
level 1 or below. The top screen shows the warning beside the icon outside
Tablet gameplay, where the icon stays in the right margin. The app checks
about every ten seconds and on return from suspend. Connecting a charger
clears the warning on the next check.

On New 3DS-family systems CircleClick requests the faster CPU clock and cache through
libctru. The C-stick follows the Circle Pad's menu navigation and repeat
behavior. The Circle Pad takes priority when both sticks are held. Use the
D-pad or Circle Pad on older systems. Playback and chart timing still follow
the audio clock.

The top screen stays flat near the slider's off position and ramps up to full
depth above it. The right-eye render target is allocated on first use, and
the second eye is drawn only when needed. The lower screen remains flat.

## Video benchmark (test build only)

Build with `make BENCHMARK=1` (or `make cia BENCHMARK=1`). Normal builds hide
the benchmark on the console and in the browser. Run `make` without it to
switch back.

**Compare an installed movie:** Import normally with **Skip videos** and
**Build benchmark pack** both unchecked. On the difficulty picker highlight
the chart and press **START → A** with the depth slider up. This runs the
same chart twice in Autoplay, first static and then with the actual installed
movie, without an SD probe or score writes. The chart and music must run at
least 32 seconds and the movie must cover seconds 1–31. Download the latest
CSV as in step 4 below before starting another test.

**Full SD and six-mode benchmark:**

1. In the paired browser, select **Import → Build benchmark pack**, then
   choose a single `.osz` with a shared video starting at 0 ms and at least
   32 seconds of chart, music and video. Send the prepared pack. It installs
   under a separate `Benchmark - ` name. Alternatively import an already
   prepared benchmark `.osz` from the SD Import folder. Don't convert it again.
2. From Home, open **Settings → Visuals → Performance benchmark**. Check
   the song and difficulty. The test selects the chart with the most hit
   objects across eligible packs. Set full 3D, plug in power and press A.
   B cancels. Sleep or HOME invalidates a run. A cancelled run leaves the
   last completed report intact. Allow about four minutes.
3. The first two stages time 128 sequential reads per block size (4, 16,
   32, 64, 128 KiB) with and without music. Six unranked Tablet Autoplay
   passes follow: static, 256×128 at 15/30/60 and 512×256 at 15/30 fps.
   The `.ccb` pack contains 32 seconds per stream, 142.5 MiB total plus a
   512-byte header. The 60 fps stress stream stores each 30 fps frame twice
   so both copies require real reads. Each pass uses song time 1–31 seconds,
   70% dim, zero calibration and the physical depth slider. Unlike regular
   play, the benchmark keeps streaming after underruns so they remain visible.
4. After the summary, return to **Wireless transfer** and open **Storage →
   Download benchmark CSV** in the paired browser. The same file is at
   `/circleclick/benchmarks/results.csv`. Only the latest completed run is
   served. No library names, player IDs or scores are included.

For SD rows, `p95_ms` and `max_ms` measure read latency. For gameplay they
measure frame intervals. `low_1pct_fps` uses the mean of the slowest 1% of
intervals. `missed_vblanks` counts extra refreshes elapsed between submissions.
Video drops count distinct scheduled frames not submitted; late and empty
counts are in gameplay draws. At ~59.8 Hz a 60 fps stream necessarily skips
some frames. Buffer occupancy includes the current frame when available.
`min_depth` verifies the stereo setting. Use the static row as the baseline
and compare like-for-like runs on hardware, not emulator timings.

## Hardware checks

- On an original 3DS or 2DS, verify touch and D-pad navigation and complete a
  chart with the slider off. On a stereo model, move the slider from off to
  maximum on Home, in Tablet mode, and on the results screen. Check that both
  eyes update and the touch targets stay aligned.
- For frame drops, install the verified CIA on an original 3DS. Enable
  **Visuals → Performance stats** and replay the same dense passage in
  Tablet mode with Autoplay, first flat, then at full depth. Record the
  lower screen with a phone. Compare Peak, CPU, GPU and the change in U
  at the same song time, away from pause and intro skip. A jump from
  ~16.7 to ~33.4 ms suggests a missed refresh. If play freezes while Peak
  stays near 16.7 ms, check audio clock progress as well as underruns.
  Check large rings, curved slider rims and reversals in each eye.
- For video, import a test set through Wireless transfer with **Skip videos**
  unchecked. Compare against the same chart without its `.ccv` file, at the
  same dim level. Verify both eyes agree, pause and restart follow the audio,
  and Double Time doesn't starve the music stream. Check for new underruns,
  frame drops and slow returns to the library, including with a slower SD card.
- Suspend with HOME and separately with the lid during a long slider, an
  intro seek, and at each stage of the resume countdown. Leave the system
  suspended for a few seconds and verify that playback and scoring continue
  from the paused position after a fresh countdown.
- Try it with menu music playing and again with music paused. Suspend during
  a slider adjustment, calibration, or key binding. Reopen Settings and
  verify the slider value, then test a held button or stylus across wake.
- Suspend during a wireless upload using a disposable library. Check that
  Storage refreshes, completed songs are visible, and the previous session is
  closed. Open a new session and check that it accepts a new pairing code.
- On a New 3DS, check C-stick scrolling in a long library and slider
  adjustment in Settings. During a chart, moving the C-stick should leave
  gameplay unchanged. Check the low-battery indicator on an unplugged system
  and again after connecting the charger.

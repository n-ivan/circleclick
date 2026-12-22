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

## Hardware checks

- On an original 3DS or 2DS, verify touch and D-pad navigation and complete a
  chart with the slider off. On a stereo model, move the slider from off to
  maximum on Home, in Tablet mode, and on the results screen. Check that both
  eyes update and the touch targets stay aligned.
- For frame drops, install the verified CIA on an original 3DS. Enable
  **Gameplay → Performance stats** and replay the same dense passage in
  Tablet mode with Autoplay, first flat, then at full depth. Record the
  lower screen with a phone. Compare Peak, CPU, GPU and the change in U
  at the same song time, away from pause and intro skip. A jump from
  ~16.7 to ~33.4 ms suggests a missed refresh. If play freezes while Peak
  stays near 16.7 ms, check audio clock progress as well as underruns.
  Check large rings, curved slider rims and reversals in each eye.
- For video, import a test set through Wireless transfer with a **Video
  background** chosen. Compare against the same chart without its `.ccv` file, at the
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

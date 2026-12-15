# CircleClick

Tap **Play** to browse songs, **Settings** to adjust the input mode,
offset and No Fail, or **Stats** to see library totals. Navigate with
the D-pad and A, or use the stylus. B goes back. Tap Exit to quit.
Press Y or tap Practice on the home screen for the built-in rhythm chart.

The home screen plays the selected song in full, starting with the first
song at launch. Tap the circular button at the top right of the touchscreen
or press X on the home screen to pause or resume. This preference also
silences browser previews and persists across launches. Gameplay audio
is independent. X in the song browser still toggles No Fail.

Native Nintendo 3DS rhythm practice. Press START, then D-pad Left or Right
to change modes without resetting the score. Press START again to resume.

| Mode | Target screen | Hit action |
| --- | --- | --- |
| Tablet (default) | Top | Aim on the bottom screen and press a hit button |
| Touch | Bottom | Tap the target; lift between hits |
| Hybrid | Bottom | Aim on the target and press a hit button |

Mode and button changes save to `sdmc:/3ds/circleclick/controls.cfg`.

## SD beatmaps

Extract each song into its own folder under `/3ds/circleclick/Songs/`.
Keep the original relative audio filenames. The browser lists standard
charts and loads the selected difficulty's JPEG or non-interlaced PNG
background for the top screen and thumbnail. Keep artwork in the relative
location named by the beatmap. Missing or unsupported images use the ocean
illustration. After a short selection delay, a 15-second preview loops at
reduced volume from PreviewTime (or 40% into the song if unspecified).
Difficulty changes on the same song don't restart audio. Play always
starts the full song from the beginning.

Supported formats include
`.osu` difficulties with circles, sliders and spinners and MP3 or Ogg
Vorbis audio. Mapped notes use the chart's Circle Size, Approach Rate and
Overall Difficulty. Older charts without AR use OD instead. Circle stacks
are offset together with their hit areas. Slider paths support linear,
Bézier, perfect arc and Catmull curves, inherited speed changes and repeats.

For a slider, hit the numbered head and follow the moving ball. Keep the
stylus down in Touch mode, or hold either hit button in Tablet or Hybrid.
Reverse direction at arrows. The follow ring is green while tracking and
red otherwise. Heads, ticks, repeats and tails each affect combo. Collect
all for 300, at least half for 100, some for 50 or none for a miss.

For a spinner, trace circles around the middle of the touchscreen in
either direction. In Tablet and Hybrid, hold a hit button while spinning.
In Touch, stylus contact alone is enough. The ring shows your progress
and the bar above it shows time remaining. Lifting and repositioning
preserves progress without counting the jump. Extra turns after the first
two beyond the target earn 1,000 points each up to a difficulty-based cap.
Bonus points do not affect accuracy.

The second bar at the top of the playfield shows health. On SD charts,
300s and 100s restore health, 50s cost a little, and misses cost more
at higher HP Drain settings. There is no drain between judgments. At zero
health, press A to retry or B for songs. Toggle **No Fail** with X in
the song browser to keep playing at zero. This preference is saved;
the built-in practice modes never fail.

Aim for the white-outlined circle first. Hits are processed in time order.
Press SELECT to show the latest signed timing error (negative is early,
positive is late). This is separate from the saved audio offset.

Use Up/Down or swipe vertically to browse songs. Use Left/Right or tap
a difficulty tab, then A or Play to start. B returns home. Tap the
touchscreen while paused to reopen the browser.
After a song, A retries and B returns to the browser. Restart the app to
rescan the SD card.

## Rhythm practice

The 30-second practice chart starts with four count-in beats at 120 BPM.
Hit the numbered targets as the outer ring reaches the inner circle.
The next target is mint. Hits within 50, 100 or 150 ms award 300, 100
or 50 points respectively. A missed note breaks the combo. Accuracy is
points earned divided by the maximum for judged notes.

At practice results, A retries and B returns home. During play, START pauses; press SELECT
while paused to switch between the chart and untimed target practice.
If audio is unavailable, the chart uses a silent clock. Check for
`sdmc:/3ds/dspfirm.cdc` on the console if silent mode appears.

## Music playback test

Copy a mono or stereo song (8–48 kHz) to the SD card. From pause, press
D-pad Up for `/3ds/circleclick/music.mp3` or D-pad Down for
`/3ds/circleclick/music.ogg` (Vorbis). This streams the full song during
untimed aim practice, not the built-in 120 BPM chart. The moving marker
tracks one second of audio, not the beat of the song.

Use START to pause, then START to resume, A to restart, or SELECT to
return to the chart. From the end screen, A retries and B returns to
the chart. Watch the elapsed time and Gaps count: the clock should freeze
on pause and the queue should never run dry during playback.

While paused, L/R adjust the saved timing offset in 5 ms steps (±250 ms).
Positive values delay the chart and marker relative to the audio.

## Build

Install devkitPro's 3DS toolchain with libctru, Citro2D and Citro3D.
Install the audio libraries with
`sudo dkp-pacman -S --needed 3ds-mpg123 3ds-libvorbisidec 3ds-libogg 3ds-libjpeg-turbo 3ds-libpng 3ds-zlib`.
Run `make` to build `circleclick.3dsx`. Run `make test` with a native C++17
compiler to exercise the coordinate mapping and practice session.

For wireless deployment, open the Homebrew Launcher netloader with Y and
run `make deploy`. Optionally set `DS_IP=192.168.1.100` in a local `.env`
using the console's address. Without it, 3dslink uses discovery.

## Code layout

- `core/Application` owns the live session, input handling and frame loop.
- `graphics/Renderer` draws both screens from a read-only application reference.
- `beatmap/` handles SD discovery, parsing and circle stacking.
- `gameplay/` handles coordinates, practice, difficulty and judgments.
- `input/` separates saved control settings from 3DS button definitions.
- `audio/` contains the playback clock, metronome and streaming decoder.

The 3DS and host builds keep separate object and header dependency files in
`build/3ds/` and `build/host/`. Use `make test` for the portable logic, or
run `build/practice-test path/to/*.osu` after building to exercise local charts.
With host libjpeg and libpng installed, `make test-images` checks texture
layout and decoding. Pass `IMAGE_FLAGS` for nonstandard include/library
paths and `IMAGE_FILES` for extra local images.

## Hardware playtest

1. Press Y from home, then START and SELECT for free practice. In Tablet mode, touch each corner.
   The top cursor should follow within the centered
   playfield, 40 pixels in from either side. Lift to freeze it.
2. Aim at the mint target and press L or D-pad Right. A hit moves the
   target; a miss flashes red and leaves it in place. Holding a button
   should not repeat. In Hybrid, repeat on the lower screen. In Touch,
   verify that dragging onto a target and pressing buttons do not score.
3. Press START to pause. Use X or Y, then an unused button, to change
   either binding in Tablet or Hybrid. START resumes, A restarts and B returns home.
4. Toggle SELECT during play to check average FPS, frame time and free
   linear memory. Check for stable 60 FPS and responsive aim on original
   hardware before moving on to the timed practice chart.

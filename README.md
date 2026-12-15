# CircleClick

Tap **Play** to browse songs, **Settings** to adjust the input mode,
offset and No Fail, or **Stats** to see library totals. Navigate with
the D-pad and A, or use the stylus. B goes back. Tap Exit to quit.

The home screen plays the selected song in full, starting with the first
song at launch and advancing through the library on completion. Use
the bottom-right music controls or L / X / R for previous, pause or
resume, and next. Songs wrap around, skipping alternate difficulties.
Play opens the library at the current song. Pausing music also silences
browser previews and persists across launches without muting gameplay.
X in the song browser still toggles No Fail.

During gameplay, press START, then D-pad Left or Right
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
illustration. Opening the library keeps the current full song playing.
Selecting a different song starts a looping 15-second preview after a short delay at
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
the song browser to keep playing at zero. This preference is saved.

Aim for the white-outlined circle first. Hits are processed in time order.
Press SELECT to show the latest signed timing error (negative is early,
positive is late). This is separate from the saved audio offset.

Use Up/Down or swipe vertically to browse songs. Use Left/Right or tap
a difficulty tab, then A or Play to start. B returns home. Tap the
touchscreen while paused to reopen the browser.
After a song, A retries and B returns to the browser. Restart the app to
rescan the SD card.

While paused, L/R adjust the saved timing offset in 5 ms steps (±250 ms).
Positive values delay the chart relative to the audio. A restarts the
song, and B returns home. Check for sdmc:/3ds/dspfirm.cdc on the console
if the audio system is unavailable.

## Build

Install devkitPro's 3DS toolchain with libctru, Citro2D and Citro3D.
Install the audio and image libraries with
`sudo dkp-pacman -S --needed 3ds-mpg123 3ds-libvorbisidec 3ds-libogg 3ds-libjpeg-turbo 3ds-libpng 3ds-zlib`.
Run `make` to build `circleclick.3dsx`. Run `make test` with a native C++17
compiler to exercise the menu, playback transitions, beatmap parser,
coordinate mapping and gameplay logic. A simulated decoder checks delayed
shutdown and repeated navigation without requiring a 3DS or song files.

For wireless deployment, open the Homebrew Launcher netloader with Y and
run `make deploy`. Optionally set `DS_IP=192.168.1.100` in a local `.env`
using the console's address. Without it, 3dslink uses discovery.

## Code layout

- `core/Application` owns the live session, input handling and frame loop.
- `graphics/Renderer` draws both screens from a read-only application reference.
- `beatmap/` handles SD discovery, parsing and circle stacking.
- `gameplay/` handles coordinates, difficulty and judgments.
- `input/` separates saved control settings from 3DS button definitions.
- `audio/` contains the playback clock, hit sounds and streaming decoder.

The 3DS and host builds keep separate object and header dependency files in
`build/3ds/` and `build/host/`. Use `make test` for the portable logic, or
run `build/gameplay-test path/to/*.osu` after building to exercise local charts.
With host libjpeg and libpng installed, `make test-images` checks texture
layout and decoding. Pass `IMAGE_FLAGS` for nonstandard include/library
paths and `IMAGE_FILES` for extra local images.

## Hardware playtest

1. Load two songs and confirm previous and next wrap around the library.
2. Pause music, change songs, and resume. Verify Play selects the displayed song.
   Switch between Home and Play repeatedly, both quickly and after a few
   seconds. Check for uninterrupted audio. Select a different song and
   return Home while its preview loads to check responsiveness.
3. Play a chart in Tablet, Touch and Hybrid modes. Verify pause, restart,
   button remapping and the return to the library.
4. Press SELECT during play to check frame timing and input accuracy.

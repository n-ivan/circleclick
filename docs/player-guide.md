# CircleClick player guide

For downloads and setup, see the [CircleClick homepage](../README.md#install).
See the [roadmap](../ROADMAP.md) for milestone scope and hardware checks.

## First launch

On first launch, choose a Mii in the system picker. CircleClick remembers
your last Mii. Tap the name above Play or press **Y** on Home to switch
players or start a temporary Guest session.

Tap **Play** to browse songs, **Settings** to adjust the input mode,
offset and No Fail, or **Stats** to see lifetime totals, history and achievements. Navigate with
the Circle Pad or D-pad and A, or use the stylus. B goes back.
From the Homebrew Launcher, use **Settings → Exit** on Home to quit.
Tap Exit or move right from Back and press A. For the installed version,
press HOME and choose Close. Pause settings never offer Exit.
Hold the Circle Pad to accelerate through a list. Return it to center
after confirming a menu choice. Settings toggles change once per tilt.

## Artwork and music

Raise the 3D slider on Home to look past the cherry blossoms and train
toward Orbital City and its ringed planet. The stylus handle projects
toward you while the tip rests on the tilted record. The song bar stays
at screen depth. Stats, Records and Mods use a dimmed view of the same city in 2D and 3D.

Song select and results place the beatmap artwork behind the screen.
Song details and the final score sit slightly forward, with the grade
letter raised above its badge. This works with all three control modes.

During Tablet play, the 3D slider pushes the song art and slider tracks
back. Approach rings settle onto the screen as the beat arrives. Successful
hits and side meters appear in front. Targets, slider balls and the cursor
stay at screen depth. Touch and Hybrid gameplay remain in 2D.

The home screen plays the selected song in full, starting with the first
song at launch and advancing through the library on completion. Use
the bottom-center music controls or L / X / R for previous, pause or
resume, and next. Songs wrap around, skipping alternate difficulties.
Play opens the library at the current song. Pausing music also silences
browser previews and persists across launches without muting gameplay.
The browser prioritizes selected artwork, then visible cards and nearby
songs in the direction of travel. It keeps up to 16 textures (4 MiB) and
reuses the least recently drawn slot outside that group. The previous
background stays visible until the new one is ready. Both eyes share
the same nine-frame fade.

Home preloads the playing song and its neighbors. After two seconds
of idle time it starts preparing other artwork, at most one new job
per second. This stops when you leave Home or audio runs short.

Decoded artwork is cached in `/circleclick/cache/backgrounds/` as
GPU-ready textures (about 256 KiB each, shared by difficulties that use
the same file). The game checks size, modification time and the first
KiB of the source, plus a checksum of the cached pixels. Missing or
damaged entries rebuild from the original. The [disk cache](cache.md)
defaults to 64 MiB, leaves 16 MiB free and evicts the least recently
used textures. Home stops idle preloading when the cache fills.
Choose RAM only to remove generated textures and disable disk writes.

## Controls and settings

X in the song browser opens [Mods](mods.md). MP3 previews use the chart's
preview timestamp or fall back to 40% of the track. Gameplay starts at
the beginning of the song.

**Settings → Gameplay → Background dim** adjusts the playfield in 10% steps.
The default is 70%. Use 0% for full artwork or 100% for a solid dark
playfield. Play waits for artwork to load before starting the song.
Press B or tap Back to cancel while loading. Missing or unreadable
artwork falls back to the ocean scene.

Tablet mode places health on the left and song progress on the right
of the top screen. The lower screen shows score, combo and accuracy
while keeping the entire tablet active. Touch and Hybrid put all five
indicators on the upper screen so the lower playfield stays clear.

Enable **Settings → Gameplay → Performance stats** for live FPS from the last frame,
average FPS and frame time over the last 30 frames, free linear
memory in KiB and audio underruns for the current stream. U0 means
the audio queue has never run dry during playback. During play the screen
opposite the playfield also shows **Peak**, the slowest frame in that window,
and its **CPU** (draw preparation) and **GPU** (queued graphics work) times
in milliseconds. These don't include every part of a frame, such as input
and waiting for refresh. SELECT toggles hit timing in place of Peak when
intro skip is unavailable.

Press START during play to see the song, score, combo, accuracy and progress.
Tap a pause option or use Up/Down and A. Settings returns to Pause and
keeps your run frozen. No Fail changes apply on restart or the next song.
Resume, START or B begins a three-second countdown on the playfield.
START or B during the countdown returns to Pause.

| Mode | Target screen | Hit action |
| --- | --- | --- |
| Tablet (default) | Top | Aim on the bottom screen and press a hit button |
| Touch | Bottom | Tap the target and lift between hits |
| Hybrid | Bottom | Aim on the target and press a hit button |

### Settings

Tap a tab or use L/R. Use Up/Down to choose a row and Left/Right to
adjust a value. Press A to toggle, bind a button or start calibration.

- **Controls** selects the mode and two distinct hit buttons. START cancels binding.
  In Tablet or Hybrid, select either hit button, let the Circle Pad center,
  then flick it to bind. For example, keep L and replace D-pad Right.
  Flick past 40% travel in any direction to hit. Hold it out for sliders
  and spinners. Return within 35% of center to release. To hit twice in
  the same direction, pull back about 20% of full travel and push out
  again by about 15%. This keeps a hold active until you release.
  Alternating across center hits on each side, even during fast reversals. The stylus still
  aims. Touch mode and menu navigation are unchanged.
- **[Audio](sound.md)** adjusts music, hitsounds and menu sounds
  separately. Drag a bar or use 5% steps. Both effect sliders preview
  the new level. Music covers menu playback, previews and gameplay.
  Charts can use custom WAV, Ogg and MP3 samples. Missing samples fall
  back to the built-in normal, soft and drum banks.
- **Gameplay** toggles No Fail for new runs and adjusts background dimming
  and performance stats. From Home it also chooses a [skin](skins.md).
  The physical slider alone controls 3D depth.
- **[Storage](storage.md)** is available from Home. View SD usage,
  manage songs, import archives, change the cache limit, clean unused
  artwork, clear all artwork or reset settings and scores separately.
  **Delete all app data** removes all players, installed songs and cache
  for both builds after confirmation. It keeps the Import inbox.

For **Audio → Calibrate timing**, listen to two clicks, then tap or press
A, L or R in time with eight beats. Use audible hitsounds for audio timing.
The suggested offset is the median signed error in milliseconds. A or a tap
applies it, replacing the old offset. B or Cancel discards it. A positive
value delays notes. Music stays paused during calibration.

Settings save to `sdmc:/circleclick/players/<id>/controls.cfg`. Missing volume fields default to 100%.

See [console controls and sleep](console.md) for C-stick navigation,
battery warnings and resuming a chart. For a HOME Menu install, see the
[optional CIA build](packaging.md).

## Wireless beatmap management

Open **Settings → Storage → Wireless transfer** and visit the displayed
HTTP address from a browser on the same trusted Wi-Fi network. Enter the
six-digit code to browse songs, send `.osz` and `.osk` files or manage storage.
The 3DS shows each song as it arrives. Press **B** to stop and refresh the
library; during a song it asks first. The connection is unencrypted.
See the [wireless guide](wireless.md) for limits and troubleshooting.

For [video backgrounds](wireless.md#video-backgrounds), open the song's
**Settings** on the browser's Import tab. Start with **Balanced** (30 fps), choose
**Native** for 400×240, or **Saver** for smaller 15 fps transfers. The movie plays behind the notes, not on the score dashboard. The
music clock controls playback, including the chart's video offset, pauses,
retries and speed mods. Gameplay still targets 60 fps. **Background dim** controls
brightness; 100% disables video reads. If the card can't keep up, the game
skips movie frames or falls back to still artwork rather than waiting.

## SD beatmaps

Copy one or more `.osz` or `.osk` files to `/circleclick/Import/`. From Home,
open **Settings → Storage → Import songs and skins**. Use Left/Right or the arrows
on **Files** to pick one archive or all of them. Videos and storyboards are
skipped by default. Select **Start import** to extract. B cancels the
remaining work. Completed songs stay in the library, and the original
archives stay in Import. Check the results for skipped files and errors.
See [archive support](import.md) for limits.

You can also extract each song into its own folder under `/circleclick/Songs/`.
Keep the original relative audio filenames. The browser lists standard
charts and loads the selected difficulty's JPEG or non-interlaced PNG
background for the top screen and thumbnail. Keep artwork in the relative
location named by the beatmap. Missing or unsupported images use the ocean
illustration. Opening the library keeps the current full song playing.
Selecting a different song starts a looping 15-second preview after a short delay at
reduced volume from PreviewTime (or 40% into the song if unspecified).
Difficulty changes on the same song don't restart audio. Play always
starts the full song from the beginning. For long intros, tap **Skip intro**
or press SELECT to jump to the countdown. [Gameplay](gameplay.md)
covers follow points, slider timing and health drain during play and breaks.

Supported formats include
`.osu` difficulties with circles, sliders and spinners and MP3 or Ogg
Vorbis audio. Mapped notes use the chart's Circle Size, Approach Rate and
Overall Difficulty. Older charts without AR use OD instead. Circle stacks
are offset together with their hit areas. Slider paths support linear,
Bézier, perfect arc and Catmull curves, inherited speed changes and repeats.
The parser accepts lines shorter than 16 KiB. A slider can contain many
joined Bézier segments, each with up to 256 control points including
its start. Linear and Catmull paths retain the 256-point limit.

If circles or slider paths would reach the screen edge, the game moves
the whole pattern inward uniformly, leaving four pixels beyond the hit
radius. Charts that already fit keep their original positions. Circle
sizes, hit timing and the full stylus range stay the same.

## Circles, sliders and spinners

Follow the brightest rim to the next target. The approach ring meets the
rim on the beat. The yellow cursor leaves a short trail and flashes mint
on a successful judgment or red on a miss. Hit feedback appears behind
the next targets so the numbers stay readable.

For a slider, hit the numbered head and follow the moving ball. Keep the
stylus down in Touch mode, or hold either hit button in Tablet or Hybrid.
Pulsing double arrows mark reversals. A dot inside a ring marks the
final endpoint. The follow ring is green while tracking and
red otherwise. Heads, ticks, repeats and tails each affect combo. Collect
all for 300, at least half for 100, some for 50 or none for a miss.

For a spinner, trace circles around the middle of the touchscreen in
either direction. In Tablet and Hybrid, hold a hit button while spinning.
In Touch, stylus contact alone is enough. The white marker follows
your angle. The outer dots fill toward the required turn count and
the bar above shows time remaining. Lifting and repositioning
preserves progress without counting the jump. Extra turns after the first
two beyond the target earn 1,000 points each up to a difficulty-based cap.
Bonus points do not affect accuracy.

300s and 100s restore health, 50s cost a little, and misses cost more
at higher HP Drain settings. There is no drain between judgments. At zero
health, press A to retry or B for songs. Choose **X → No Fail** in
the song browser to keep playing at zero. This preference is saved.

Aim for the white-outlined circle first. Hits are processed in time order.
Press SELECT to show the latest signed timing error (negative is early,
positive is late). This is separate from the saved audio offset.

## Library and results

Swipe vertically to scroll the library. Tap a song banner or press A on
it to expand or collapse its difficulties. Only one song opens at a time.
Up/Down moves through song banners and visible difficulties without
opening or closing songs. Coloured marks indicate Overall Difficulty.

Tap a difficulty to see its mapper and personal best. Double-tap it or
press A while it is highlighted to play. Choose Song select while
paused to reopen the browser.

| Button | Library action |
| --- | --- |
| B | Return home, or cancel loading. You can also tap the top-left arrow. |
| L | Search titles, artists, mappers and difficulty names with the system keyboard. Submit a blank search to clear it. |
| SELECT | Open the filter list: All, Favourites, Played or Unplayed. An active collection can be cleared there. You can also tap the filter button. |
| R | Add or remove the selected song as a favourite |
| X | Open [Mods](mod-controls.md) and choose gameplay effects |
| Y | Open [Records](progression.md) for scores by difficulty, mod combinations and collections |

Favourite songs have a heart on their banner. A Guest's favourites last for the
session. You can also manage them under **Records → Collections → Favourites**.

Search ignores ASCII case. Played means any difficulty has reached Results.
Favourites follow the audio file, while personal bests and play counts
follow the selected chart. Returning Home restores the full library.
Press A or tap Clear filters if no songs match.

Results shows your grade, score, combo, accuracy and judgment totals.
The timing graph groups circle hits and slider heads in 20 ms bins.
Cyan is early, white is centered and pink is late. The mean uses the
actual signed offsets. Tap Retry or press A to replay. Tap Songs or
press B to return to the browser. Restart the app to rescan the SD card.

While paused, L/R adjust the saved timing offset in 5 ms steps (±250 ms).
Positive values delay the chart relative to the audio. X/Y rebind the two
hit buttons in Tablet and Hybrid. Check for `sdmc:/3ds/dspfirm.cdc` on the console
if the audio system is unavailable.

## Mii profiles

Stats counts clears and failures that reach Results, including their
active playtime and accuracy weighted by judged objects. Quitting or
retrying partway through does not count. Only clears set personal bests.
Higher scores win, with accuracy breaking ties. No Fail clears qualify
and are marked. Autoplay stays out of local records and totals. Records follow each chart's SD path.

Each Mii has separate scores, collections, stats, achievements, controls,
calibration and mods. Songs and cached artwork are shared. **Y → Records**
in the Library ranks each Mii's best clear on the selected difficulty.
Use **X** there to see your own top ten. See [progression](progression.md).

Guest progress lasts until switching players or quitting. Guest cannot open
Storage. Cancelling the initial picker starts a Guest session. Cancelling
during a switch keeps the current player.

CircleClick ignores the previous unlinked save and settings. Back up the
`players` directory and `last-player` files under `sdmc:/circleclick/`.
Each Mii's directory includes alternating checksummed `profile.a` and
`profile.b` slots. If neither existing copy is readable, progress stays
in memory to protect the originals.

## Build

Follow the [development setup guide](dependencies.md) to build CircleClick,
then [deploy to a 3DS](dependencies.md#deploy-to-a-3ds) using the Homebrew
Launcher or FTP and FBI.

## Code layout

- `core/Application` owns the live session, input handling and frame loop.
- `core/StorageController` runs the Storage screen actions and reports their result.
  It is portable. `core/ApplicationStorage.cpp` connects it to the renderer,
  audio and wireless worker.
- `graphics/Renderer` draws both screens from a read-only application reference.
- `beatmap/` handles SD discovery, parsing and circle stacking.
- `gameplay/` handles coordinates, difficulty and judgments.
- `input/` separates saved control settings from 3DS button definitions.
- `audio/` contains the playback clock, hit sounds and streaming decoder.

## Automated tests

Run `make test` for portable logic and loopback HTTP checks,
`make test-images` for artwork and `make test-web` for browser import.
Use `make test TEST_ARGS='--test-case=*rapid*'` for the Home/Play freeze
regression. See the [testing guide](testing.md) for the test files,
filters, optional local charts and image library flags. Write new cases
around observable outcomes. See the [behaviour test guide](tests.md).

## Hardware playtest

On Home, move the 3D slider slowly from off to full. Check that the
stylus touches the same spot, the train clears the skyline, the planet
stays behind the city and the song bar stays still. Watch the blossoms
and the right edge of the bridge for gaps when crossing zero. Visit Settings and Stats with the slider up. Check that
the city retains its depth and the stats remain readable. In Play, switch songs and check
the artwork edges. On results, lower the slider and check that the grade
settles into the badge and the score returns to its flat position.

In Tablet mode, sweep the slider during a busy section with repeating
sliders. Check that the ball, cursor and heads stay aligned, the background
covers both edges and overlapping tracks have even shading in both eyes.
Compare live FPS with 3D off and at full depth on an original 3DS. Pause
and resume to check that depth returns without moving the targets.

1. Load two songs and confirm previous and next wrap around the library.
2. Pause music, change songs, and resume. Verify Play selects the displayed song.
   Switch between Home and Play repeatedly, both quickly and after a few
   seconds. Check for uninterrupted audio. Select a different song and
   return Home while its preview loads to check responsiveness.
3. Play a chart in Tablet, Touch and Hybrid modes. Verify pause, restart,
   button remapping and the return to the library. Open Settings from
   Pause, change dimming and back out. Confirm the score and progress
   stay frozen. Cancel one countdown with B, then resume and check sync.
4. Test volume at 0%, 50% and 100%. Try calibration, cancel once and
   apply once. Reopen the app to verify saved settings.
5. Turn on performance stats and alternate Home, previews and gameplay.
   Check for U0 and stable free memory after artwork has loaded. Press
   SELECT during play to check frame timing and input accuracy.

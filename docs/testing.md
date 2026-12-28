# Testing CircleClick

Run commands from the repository root. The default tests work offline
with a native C++17 compiler, Make, POSIX threads and zlib. See [dependencies](dependencies.md)
for the console toolchain and doctest version.

See [test expectations](tests.md) for how to choose behavioral assertions.

## Wireless transfer

`make test` includes loopback socket tests. Allow local listening for
the test process. `make test-web` builds and checks the actual WebAssembly
module and bundled worker with Node and in-memory fflate ZIP fixtures. It
exercises valid and invalid archives, metadata, asset preservation, filtering,
stream lengths and CRC32 checksums. The host tests also cover corruption, interrupted
uploads, path conflicts, cleanup and retry without overwriting an existing song.
It also converts numbered clips from `web/fixtures` and checks every frame,
then prepares a song over plain HTTP in Chrome or Chromium. The page test pairs
with a pretend console and checks loading, failed connections, artwork reuse and
settings for each song.
Set `CHROME` to use a specific browser. Without one the browser checks are
skipped, except in CI.
Run `npm --prefix web run check` to repeat the strict type check.

Use [make manager](wireless.md#local-development) with disposable files,
then repeat on a 3DS. Try an incorrect code followed by the displayed code.
Drop two sets into Import, give one different settings, cancel one upload and
retry it. Check duplicate handling, search, both layouts, a difficulty
deletion and confirmed bulk removal. Check that clearing cache and deleting
an archive leave installed songs and records intact. Stop with B mid-upload,
then reopen and check that the old session no longer works. Finish a transfer
and play the new song after returning to the menu.

## Logic tests

```sh
make test
make test TEST_ARGS='--list-test-cases'
make test TEST_ARGS='--test-case=*rapid*'
build/gameplay-test '--test-case=Menu music*'
build/gameplay-test '--source-file=*sliders.cpp'
build/gameplay-test --help
```

`TEST_ARGS` passes options to doctest. Quote wildcard filters when invoking
the binary directly. The summary reports cases and individual assertions.
The external chart case is skipped by default because it needs local files.
When using a filter, check the number of cases run. A typo can select zero.

| File under `tests/` | What it checks |
| --- | --- |
| `import.cpp` | Archive extraction, skips, duplicate protection, cancellation and failed imports |
| `storage.cpp` | Usage, shared files, confirmations and persistence after reset |
| `sound.cpp` | Audible cues, bank selection, overlapping holds, volume, fallback and decoding |
| `gameplay_flow.cpp` | Intro skipping, breaks, follow points and health drain |
| `beatmap.cpp` | Parser input, long segmented sliders, line limits, paths, metadata, combo colours and sorting |
| `circles.cpp` | Hit windows, approach rate, stacking, accuracy, health and No Fail |
| `sliders.cpp` | Paths, ticks, repeats, speed, release and recovery |
| `spinners.cpp` | Rotation tracking, direction changes, lift and scoring |
| `settings.cpp` | Slider drags, tab switching, calibration timing and outlier rejection |
| `controls.cpp` | Input modes, Circle Pad flicks and holds, hit filtering, background dimming and legacy settings |
| `coordinates.cpp` | All 76,800 touch positions, edge padding, stacked notes and slider bounds on both displays |
| `hit_art.cpp` | Texture coverage, approach rings, hit feedback, slider simplification, cache invalidation and spinner tracking |
| `frame_stats.cpp` | Live FPS, rolling frame time and recovery after a slow frame |
| `gameplay_stereo.cpp` | Fixed aim, layer order, ring convergence, background coverage and flat lower screen |
| `menu_stereo.cpp` | Song information, score, badge and grade depth order and flat positions |
| `record_mesh.cpp` | Logo bounds in both eyes, tilt and stylus contact |
| `home_stereo.cpp` | Screen coverage and depth order from the planet to the foreground |
| `pause.cpp` | Pause actions, Settings return path and timed resume |
| `menu.cpp` | Touch and button navigation, settings and difficulties |
| `library.cpp` | Search, filters, manual expansion, vertical navigation, double taps and scrolling long lists |
| `menu_pad.cpp` | Circle Pad drift, diagonal input, held repeats and navigation lockout |
| `menu_music.cpp` | Playback requests, 1,000 Home/Play round trips, slow shutdown, pause and looping |
| `playback.cpp` | Preview timing, fades, underruns, offsets and track end |
| `mods.cpp`, `mod_controls.cpp` | Mod conflicts, scoring, gameplay and saved choices |
| `progression.cpp` | Local scores, collections, history and save migration |
| `console.cpp` | Sleep, wake, battery state and input handling |
| `players.cpp` | Mii selection, isolation, identity recovery, per-difficulty rankings and resets |
| `profile.cpp` | Grades, records, lifetime totals, save integrity and recovery |
| `timing.cpp` | Results histogram, mean timing inputs and excluded judgments |
| `local_charts.cpp` | Optional song selection and simulated perfect plays |
| `artwork_queue.cpp` | Selection priority, cancellation, Home preloading, eviction and fade reversal |
| `skins.cpp` | Skin files and settings, menu accent, the picker, saved choices and deletion |
| `images.cpp` | Skin conversion, texture addressing, cancellation, decoding, persistent cache integrity and invalidation |

### Local charts

Keep each extracted chart next to its referenced audio and pass the
`.osu` files as positional arguments. The runner checks that audio files
open, then simulates hits and verifies the score. It does not decode audio.

```sh
make build/gameplay-test
build/gameplay-test '--test-case=External*' "/path/to/song folder/"*.osu
```

## Image tests

Follow the [image test setup](dependencies.md#image-tests) for your platform.
The tests check the title, ocean and Orbital City layers. Append
`IMAGE_FILES='path/to/cover.jpg'` to the command to include a local JPEG.

The same doctest filters work through `TEST_ARGS`.

## Adding a case

Add a named case to the relevant file or create a new `tests/*.cpp`.
The Makefile discovers logic tests automatically. The separate image
target shares `main.cpp`, which owns the doctest implementation and puts
positional paths in `testFiles` from `inputs.hpp`. Only cases named
`External*` require file arguments.

```cpp
#include <doctest/doctest.h>
#include "audio/Playback.hpp"

TEST_CASE("Playback - negative offset advances the clock")
{
    CHECK(practice::adjustedTime(1000, -50, 3000) == 1050);
}
```

Use `CHECK` for independent expectations, `REQUIRE` when later steps depend
on success, and `CAPTURE` to report inputs inside loops. Keep generated
fixtures in `build/` and remove them after use. Keep cases independent so
each can run alone. If a new production source is needed, include it in
`HOST_SOURCES` in the Makefile.

Home uses a single 512×512 RGBA8 atlas (1 MiB). Keep the order of
`HOME_LAYERS` in the Makefile aligned with `HomeStereo.hpp`. The sky,
city, railway and blossoms share a draw call. Their meshes extend
past the screen edges to cover the maximum horizontal eye shifts.
The sky mesh rounds the planet and the rail mesh brings the nearer
end of the train forward. The white wordmark sits above a navy shadow.

`RecordMesh.cpp` builds the tilted vinyl and stylus once. The vertex
shader shifts each vertex by its own depth times the signed slider
value. The same geometry is drawn at zero depth. `vinyl.png` is the
fallback if the model cannot be allocated. `assets/title.png` covers
failure of the entire scene. The launcher uses `assets/icon.png`.
Check both eye views after changing artwork or geometry.

For a slider stress check, compare the same chart with six and sixteen
visible curved paths at full depth. The renderer keeps one screen-space
stroke per visible note and applies the eye shift when drawing. Merged
segments must stay within half a pixel of all original stroke samples.
The original slider path still drives judgment and ball movement.

The menu stream double can delay shutdown deterministically. It cannot
measure SD latency, audio glitches, frame pacing or stylus feel. Run the
[hardware checklist](../README.md#hardware-playtest) for those.

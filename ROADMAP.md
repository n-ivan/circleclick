# CircleClick roadmap

Target the original 3DS at 60 FPS. Keep the physical 3D slider in charge
of depth and preserve offline play, user beatmaps and existing saves.
The review branch adds 12, 13 and 17. Hardware verification
is tracked separately from implementation.

## Implemented · hardware checks pending

- [x] **9.7.1 Storage budget**. Default to 64 MiB. Offer RAM only and
  16/32/64/128/256 MiB limits, least recently used eviction, orphan
  cleanup, an SD reserve and bounded idle preloading.
- [x] **9.7.2 Storage settings**. Show usage and free space. Confirm cache
  cleanup, settings reset and score reset. Allow changes only from Home.
- [x] **9.7.3 Beatmap management**. Sort by size, identify broken charts,
  delete difficulties or song folders after confirmation and keep records.
- [x] **10.1–10.2 Hit samples**. Normal, whistle, finish and clap with
  normal, soft and drum banks, timing points and object overrides.
- [x] **10.3 Custom samples**. Resolve local beatmap audio with bounded
  memory and built-in fallbacks.
- [x] **10.4 Sliders**. Ticks, repeat and endpoint sounds, held loops.
- [x] **10.5 Feedback**. Combo breaks, spinner completion and failure.
- [x] **10.6 Interface**. Menu sounds with independent volume.
- [x] **10.7 Audio performance**. Keep decoding and file I/O off the hit
  path, check overlap, playback gaps and timing.
- [x] **11 Gameplay fidelity**. Check stacking, add follow points, breaks,
  intro skipping and countdowns, improve slider timing and health drain,
  diagnose incompatibilities and regression-test real charts.
- [x] **14 Native import**. Read .osz files from the SD Import directory.
  Show extraction progress, skip duplicates, optionally omit video and
  storyboards, report failures, refresh the library and prepare artwork.
- [x] **19.1–19.3 Wireless transfer**. Start a temporary server from
  Storage, pair a browser and manage the SD library through scoped operations.
- [x] **19.4–19.5 Browser import**. Reuse the C++ importer through
  WebAssembly, preview files, optimize artwork and queue transfers.
- [x] **19.6–19.7 Library and storage**. Search and inspect songs, confirm
  bulk deletions, clear cached art and remove archived imports. See the
  [wireless guide](docs/wireless.md).
- [x] **15.1 osu! skins**. Read circles, numbers, approach rings, slider art,
  cursor, trail and colours, with built-in art for anything missing.
- [x] **15.2 Skin choice**. Import `.osk` files or copy folders, preview on the
  top screen, save per Mii, delete, and tint the menus. See [skins](docs/skins.md).
- [x] **15.3 Wireless skins**. Send `.osk` files from the browser page.
- [x] **Video backgrounds**. Convert movies in the browser and stream them
  behind the notes. See [supported movies](docs/wireless.md#video-backgrounds).

- **12 Mods**. No Fail integration, Easy, Hard Rock, Hidden, Double Time,
  Half Time, Flashlight, Autoplay, conflicts, multipliers and saved choices.
- **13 Progression**. Per-chart leaderboards, mod records, result and best
  comparisons, history, collections, lifetime statistics and achievements.
- **17 Console integration**. Sleep, automatic pause, battery alerts, New
  3DS and C-stick support, stereo polish, banner, icon and CIA packaging.

See [mods](docs/mods.md), [progression](docs/progression.md),
[console behaviour](docs/console.md) and [packaging](docs/packaging.md).
Check real sleep and wake, battery alerts, C-stick input, stereo comfort,
frame pacing and the animated HOME Menu banner on hardware.

## Deferred

- **15.4 More skin parts**. Judgments, spinners, follow points, hitsounds and
  a separate slider end. The texture has room for a few more small images.
- **15.5 Home themes**. Replace the Home scene. Its stereo layers need size
  and depth rules first.
- **16 Replays**. Record input, replay, seek, change speed, inspect timing
  and race a personal best ghost.
- **18 Release**. Profile hardware, stress large libraries and saves, check
  memory and recovery, add onboarding, help, error screens, CI and releases.

## Reference and verification

The local ppy/osu checkout at `61f9a9fd67` has hit types and banks in
`osu.Game/Audio/HitSampleInfo.cs`, custom and edge samples in
`Rulesets/Objects/Legacy/ConvertHitObjectParser.cs`, slide loops in
`Rulesets/Objects/HitObject.cs` and ticks and spinner bonuses in the
standard ruleset. See also `Screens/Play/ComboEffects.cs`,
`Screens/Play/FailAnimationContainer.cs` and the audio volume settings.
CircleClick supplies its own sounds. UI gain and latency work are native
adaptations of separate effect and hitsound controls and audio tuning.

Tests should describe observable outcomes. Exercise destructive operations
on disposable libraries. Verify audio balance, original-console frame
pacing, SD throughput, touch controls and stereoscopic comfort on hardware.

# Sound

**Settings → Audio** has separate Music, Hitsounds and Menu sounds levels.
Touch a slider or use Left/Right in 5% steps. The Hitsounds control also
sets gameplay feedback and the calibration click. Menu sounds cover
navigation, confirmation and back actions. Both effect controls preview
their own level as it changes.

The `v1` settings record stores menu volume after `cacheMiB`. Files
written before this field default to 100% menu volume.

## Beatmap samples

CircleClick synthesizes its own normal, soft and drum banks. Every hit
has a normal sound and may add whistle, finish and clap. The chart's
general sample defaults and red and green timing points supply the bank,
index and volume. Nonzero object settings override those defaults. A
slider edge can override the head, repeat or tail sound flags and banks.
Collected ticks and edges play at their scheduled chart times. Holding
and following a slider sustains its slide loop and optional whistle
until release, leaving the slider, pause or completion.

A named file replaces the normal layer and can be relative to the chart
folder. Numbered bank samples use names such as `soft-hitclap2.wav`.
Index 1 uses the unnumbered file. Higher indices try the numbered name,
then the unnumbered name. Supported files are PCM WAV, Vorbis Ogg and
MP3 at 8–48 kHz with one or two channels. Named files take precedence over
bank files. Missing, unsupported, over-budget or invalid samples fall
back to the synthesized sound for that bank.

## Playback and checks

The loading screen resolves and decodes samples for the selected chart.
Restart reuses those clips. Each source file is limited to 512 KiB and
two seconds, and the chart cache holds up to 64 clips and 2 MiB of PCM.
Preloading stops after 192 distinct sample requests or 384 candidate
paths. Each candidate path is checked once per load. Cues using the same
file share one PCM buffer. Chart updates enqueue PCM on separate NDSP channels, with
ten channels for hit layers, room for two active slider loops with
whistle, and dedicated menu and gameplay feedback channels. Additional
hit layers are dropped once the hit channels are occupied.

Run `make test` and `make all`. The MP3 tests use `tests/fixtures/two-tones.mp3`,
an original half-second mono recording of 440 Hz and 880 Hz sine waves
encoded at 22,050 Hz and 48 kbps with gapless metadata. They check duration,
seeking and cancellation. The other sound tests use disposable fixtures
under `build/` and cover simultaneous hit cues, timing changes, custom
sample paths and PCM decoding, slider events and held input, and combo
break, spinner and fail feedback.

On an original 3DS, use a disposable chart with short custom samples,
stacked notes with multiple hit layers, and a slider with several ticks
and repeats. Listen for the layers sounding together, a continuous loop
during the hold, silence on release and pause, and distinct repeat and
tail cues. Listen for gaps in song playback during dense hits. Compare
Music, Hitsounds and Menu sounds separately at 0% and 100%, then use
timing calibration and the frame-time display to check latency and
frame pacing.

For decoder changes, try both constant and variable bitrate MP3s. Switch
quickly between Home and Play while previews load. Listen for delayed or
overlapping audio, then skip a long intro, pause and retry. Confirm the
playfield stays in sync and the underrun count stays at zero. Files without
a duration tag may take longer to preview because the decoder counts frames.

## Gameplay integration

`ChartSound` accepts one-shot cues via `play` and slider states keyed by
note index via `slide`. Submit each actively followed slider once per
update, then call `endSlides` even when the active set is empty. An
omitted slider stops looping. Emit edge and tick cues only when their
checkpoint is collected and resolve them at the checkpoint timestamp.
Call `Audio::clear` when pausing or restarting and `Audio::unload` when
leaving the chart.

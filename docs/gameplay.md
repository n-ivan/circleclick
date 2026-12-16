# Gameplay

## Intros and breaks

Press **SELECT** or tap **Skip intro** on the lower screen during a long intro.
The skip leaves the first approach and countdown visible. SELECT toggles the
hit timing display when skipping is unavailable. The playback clock resumes
at the actual decoder position. Lifetime play time excludes the skipped audio.

The opening countdown follows the beatmap's `Countdown` speed and
`CountdownOffset` in beats. It uses the tempo at the first object.
Short intros show the digits that fit between audio start and the countdown
end. The pause menu's resume countdown runs separately.

Declared breaks of at least 650 ms in playable gaps pause health drain and
preserve combo. The break indicator shows the remaining time. Breaks that touch
objects are clipped to the gap between the previous judgment window or slider
tail and the next early hit window.

## Objects and health

Circles and sliders use the format's legacy or modern stacking rules. Follow
points connect nearby-in-time objects in the same combo when they have enough
space between them. A connection starts at the stacked slider tail after its
final repeat. New combos, spinners and declared breaks end the connection.

Slider heads, ticks, reversals and tails contribute to combo. A following
slider keeps its own checkpoints while later objects can be hit. Tick timing
uses the map's tempo, inherited velocity and tick rate. Inherited NaN timing
points suppress ticks. The tail accepts early release when the stylus was
tracking in the last 36 ms, or half the slider duration for shorter sliders.
Small gaps between input samples use the cursor position at the checkpoint.
A gap over 50 ms loses that interpolation, and a pause clears input history.

Health drains between the first object and the last circle, slider tail or
spinner end. Drain is 1 to 4 HP per second across the beatmap's HP range.
Judgments change HP as they resolve. No Fail keeps play running at zero HP
and allows subsequent hits to restore it.

## Verification

Run the host checks and build the handheld target.

```sh
make test
make
```

To check extracted charts with their original audio, pass the files to the
optional replay case. It opens the referenced audio read-only and drives the
chart with timestamped input. A replay failure reports the chart path, playback
time, pending object and combo. The summary shows object and checkpoint counts
and checks the achieved combo and accuracy.

```sh
build/gameplay-test '--test-case=External*' "/path/to/extracted song/"*.osu
```

For a console check, use a disposable SD library. Start a chart with a long
intro, skip with each control and confirm that the first countdown and hit line
up with the music. Repeat with MP3 and Ogg, and pause during the countdown and
during a break. Check follow points, late slider ticks and a repeated slider
in each input mode. Use the original 3DS to check seek delay, audio
synchronization, frame pacing and stereoscopic readability.

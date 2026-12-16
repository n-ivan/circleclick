# Gameplay mods

Open Mods with **X** in the library. The No Fail option in Settings controls the same flag. Mods apply when a chart starts or restarts. Enabling Easy replaces Hard Rock, and enabling Double Time replaces Half Time. The other mods can be combined.

| Mod | Effect | Score factor |
| --- | --- | --- |
| No Fail (NF) | Play continues if health reaches zero. | 0.50× |
| Easy (EZ) | Halves circle size, approach rate, overall difficulty, and HP drain settings. Circles grow, timing windows widen, and spinners require fewer rotations. The playfield fits the larger circles on the touch screen. | 0.50× |
| Hard Rock (HR) | Raises circle size by 30% and the other difficulty settings by 40%, up to 10. Mirrors circles and slider paths vertically. | 1.06× |
| Hidden (HD) | Fades hit objects before their scheduled hits. | 1.06× |
| Double Time (DT) | Plays the song and chart at 1.5× speed. | 1.12× |
| Half Time (HT) | Plays the song and chart at 0.75× speed. | 0.30× |
| Flashlight (FL) | Restricts the visible playfield around the cursor. | 1.12× |
| Autoplay (AT) | Demonstrates circles, slider holds and repeats, and spinners. Results are unranked and skip profile saves. | 0.00× |

Score factors multiply together. The final score includes spinner bonus before multiplication and rounds to the nearest whole point. Accuracy uses the original judgments. Existing best scores retain their saved values.

Double Time and Half Time use hardware playback-rate changes, so pitch changes with speed. The audio position drives the chart in the beatmap's original milliseconds. Calibration and measured hit offsets stay in real milliseconds. Intro skip seeks to the matching source position, pause freezes gameplay, and retry starts from the beginning at the selected rate. Menu music and hitsounds play at their normal rates.

Autoplay uses exact chart timestamps for hits, slider checkpoints, and spinner movement, including when frames arrive late. The visible cursor follows the current object and moves to the next one. If hit objects overlap, Autoplay handles each object's input independently. Pause, retry, and intro skip remain available.

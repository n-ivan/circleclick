# Skins

CircleClick reads osu! skins. A skin changes the circles, numbers, approach
rings, sliders, cursor and trail, and gives the menus an accent colour.
Anything a skin leaves out keeps the built-in look.

## Install and choose

- **From a browser.** Open **Settings → Storage → Wireless transfer** and
  send `.osk` files from the page's **Import** tab. See [wireless](wireless.md).
- **From an `.osk` file on the SD card.** Copy it to `/circleclick/Import/`, then open
  **Settings → Storage → Import songs and skins**. Only the files that
  CircleClick can use are extracted. The archive stays in Import.
- **From a folder.** Copy an unpacked skin to `/circleclick/Skins/`.
  A skin inside one more folder also works.

Open **Settings → Gameplay → Skin** from Home. Moving through the list
previews each skin on the top screen. Press **A** to use it, or **B** to
leave without changing anything. **X** deletes the skin after confirmation.
Folders without any [supported images](#supported-files) aren't listed.
Skins are shared on the SD card, and each Mii keeps its own choice. A Guest's
choice lasts until the session ends. If the chosen skin is deleted or can't
be read, the game returns to the built-in look and forgets the choice.

The Skin row is hidden in Settings while a song is paused.

## Supported files

| Part | Files |
| --- | --- |
| Circles | `hitcircle`, `hitcircleoverlay`, `approachcircle` |
| Numbers | `default-0` to `default-9`, or the font named by `HitCirclePrefix` |
| Sliders | `sliderb0` or `sliderb`, `sliderfollowcircle`, `reversearrow`, `sliderscorepoint` |
| Cursor | `cursor`, `cursormiddle`, `cursortrail` |

Files are PNGs up to 1024×1024. The `@2x` version is used when there is no
normal one. A number font needs all ten digits. Animations show their first frame.

CircleClick reads these settings from `skin.ini`:

| Section | Settings |
| --- | --- |
| `[General]` | `Name`, `Author`, `CursorCentre` |
| `[Colours]` | `Combo1` to `Combo8`, `SliderBorder`, `SliderTrackOverride`, `MenuGlow` |
| `[Fonts]` | `HitCirclePrefix`, `HitCircleOverlap` |

A beatmap's own combo colours come first, then the skin's.

The menu accent is the first colour that isn't grey, black or white among
`MenuGlow` and the combo colours. Skin authors can choose one instead:

```ini
[CircleClick]
MenuAccent: 60,190,255
```

Very light or dark accents are adjusted so white text stays readable.

## Differences from osu!

- Later circles are dimmer, so the next target still stands out.
- Coloured `hitcircle` art is shaded by brightness, then takes the combo colour.
- The cursor doesn't rotate. An invisible cursor falls back to the built-in one.
- The final end of a slider keeps CircleClick's dot and ring.
- Judgments, spinners, follow points, sounds, the score display and the Home
  artwork stay as they are.

## How it works

`Skin` in `source/storage/Skins.cpp` finds files and reads `skin.ini`.
`SkinArt` converts them to 512×256 pixels on a worker thread, and `HitSkin`
copies the result into the lower half of the gameplay texture between frames.
The upper half always holds the built-in art. Both halves share a texture, so
mixing them stays in one sprite batch, and nothing reads the SD card during play.

A circle is two sprites: its shape in the combo colour, then its shading and
overlay. That matches the built-in circle's cost and avoids changing tint modes.
Play waits for the chosen skin to finish loading.

## Checks

```sh
make test TEST_ARGS='--test-case=*kin*'
make test-images TEST_ARGS='--test-case=Skins*'
```

In an emulator or on a console, import an `.osk` from the SD card and
from a browser, move through the list
quickly, and play charts with and without their own colours. Check that a
deleted skin returns to the built-in look. On an original 3DS, compare
frame times with and without a skin on overlapping sliders at full depth.

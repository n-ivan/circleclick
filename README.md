# <img src="assets/icon.png" width="40" height="40" alt=""> CircleClick

CircleClick is an unofficial, native port of [osu!standard](https://osu.ppy.sh/)
gameplay for Nintendo 3DS. Use the touch screen like a drawing tablet and
watch the playfield in stereoscopic 3D, or tap the circles directly.
Bring your own beatmaps and play offline on an original or New 3DS.

**[Download CIA](https://github.com/n-ivan/circleclick/releases/latest/download/circleclick.cia)**
· **[Download 3DSX](https://github.com/n-ivan/circleclick/releases/latest/download/circleclick.3dsx)**
· [Release notes](https://github.com/n-ivan/circleclick/releases/latest)
· [Player guide](docs/player-guide.md)

![CircleClick title art with a train passing through Orbital City beneath a ringed planet](assets/title.png)

## Install

**HOME Menu (CIA)** requires custom firmware and a CIA installer. In [FBI](https://github.com/Steveice10/FBI),
open **Remote Install → Scan QR Code**, scan the code below and confirm.
For an SD install, copy `circleclick.cia` to the card, find it in FBI and
choose **Install CIA**.

<a href="https://github.com/n-ivan/circleclick/releases/latest/download/circleclick.cia"><img src="docs/install-qr.png" width="228" alt="FBI QR code for the latest CircleClick CIA"></a>

**Homebrew Launcher (3DSX)** users can copy the file to
`/3ds/circleclick/circleclick.3dsx` on the SD card and launch it from the
Homebrew Launcher. Both formats share songs, saves and settings in
`/circleclick/` on the SD card. [Storage guide](docs/storage.md)

If songs are silent, check that your console has `/3ds/dspfirm.cdc`.

## Add beatmaps

CircleClick plays supported osu!standard charts with circles, sliders and
spinners, using MP3 or Ogg Vorbis audio. Supply your own songs and beatmaps.
Compatibility varies by chart, and videos and storyboards are skipped by
default during import. [osu! beatmap listings](https://osu.ppy.sh/beatmapsets)

- **Import over Wi-Fi.** Open **Settings → Storage → Wireless transfer** on
  the console. In a browser on the same trusted Wi-Fi, open the displayed
  address and enter the six-digit code. The console's built-in web app
  lets you upload `.osz` files directly, browse your library and delete songs.
  For video backgrounds, open a song's **Settings** before sending. Your browser
  converts supported movies for the 3DS. No desktop app or FTP server is
  required. Press **B** on the console
  when finished. [Wireless guide](docs/wireless.md)
- **Import from SD.** Copy `.osz` archives to `/circleclick/Import/`, then
  choose **Settings → Storage → Import songs and skins**. The original archives stay
  on the card. [Supported archives and limits](docs/import.md)

## Add skins

CircleClick reads osu! skins. Send an `.osk` file with wireless transfer, or
copy it to `/circleclick/Import/` and choose **Settings → Storage → Import
songs and skins**. Then pick it in **Settings → Gameplay → Skin**.
[Skin guide](docs/skins.md)

## Play

Choose a Mii, then select **Play**. Hit circles when their approach rings
meet the rims, follow the slider balls and trace circles for spinners.
Switch control modes or bind your hit buttons in **Settings → Controls**.
For fast streams, try binding a Circle Pad flick to one of your hit buttons.

| Mode | How to play |
| --- | --- |
| **Tablet** (default) | Aim with the stylus on the bottom screen and press a hit button. Targets appear on the top screen. |
| **Touch** | Tap targets directly on the bottom screen. |
| **Hybrid** | Aim at targets on the bottom screen and press a hit button. |

Navigate with the stylus, Circle Pad or D-pad. Use **A** to select,
**B** to go back and **START** to pause. On systems with a 3D slider, raise
it for depth on Home and during Tablet play. [Controls and gameplay](docs/player-guide.md#controls-and-settings)

Each Mii has separate scores, collections, stats and settings. Press **Y**
on Home to switch players or start a temporary Guest session. Use **Y**
in the Library to see the selected difficulty's local leaderboard.
[Profiles and progression](docs/progression.md)

## Build from source

Follow the [development setup guide](docs/dependencies.md) for macOS and Linux.
Run `make` for the Homebrew Launcher or `make test-cia` to build and verify
the HOME Menu package.

<a name="hardware-playtest"></a>

[Testing guide](docs/testing.md) · [Hardware playtest](docs/player-guide.md#hardware-playtest) · [Roadmap](ROADMAP.md)

## License

CircleClick is an independent fan project and is not affiliated with ppy or Nintendo.
The project's original code is available under the [MIT License](LICENSE).
See [third-party notices](THIRD_PARTY_NOTICES.md) for dependencies and assets.

# HOME Menu CIA

`make cia` builds an installable homebrew title at
`build/packaging/circleclick.cia`. Use `make` for the Homebrew Launcher release.
Both builds share the game code, icon and RomFS. Make compiles the entry point
separately so only the 3DSX offers **Settings → Exit**, even in an emulator.
To close the installed game, press HOME and choose **Close**.

## Build

Use the [normal CircleClick build dependencies](dependencies.md), Python 3,
[Project_CTR makerom](https://github.com/3DSGuy/Project_CTR) and
[bannertool 1.2.3](https://github.com/carstene1ns/3ds-bannertool), plus ImageMagick 7
(`magick`) for the default banner. Use native executables
for your build host. Place the two executables in the ignored `build/toolchain/`
directory or add them to PATH. Explicit paths passed to Make take priority.

```sh
make cia MAKEROM=/path/to/makerom BANNERTOOL=/path/to/bannertool
make test-cia MAKEROM=/path/to/makerom BANNERTOOL=/path/to/bannertool
```

`test-cia` builds the package and checks its title ID, unencrypted executable
content, embedded SMDH and banner, the built-in banner's animation loop, and the
presence of each source RomFS payload. The recipe uses makerom's test target and unencrypted NCCH settings.
It needs no external keys or Nintendo SDK. A retail signature validator
will reject the homebrew ticket, title metadata, and access descriptor.

## Startup and banner

The CIA omits makerom's Homebrew launch logo. CircleClick draws the pink
vinyl and white wordmark on black on the top screen while loading the song
library. The logo stays up for at least 650 ms, including library load time.
The 3DSX skips this screen.

Make builds `build/packaging/banner.png` from the same `assets/stereo/vinyl.png`
and `assets/stereo/wordmark.png` used by the game. The banner includes a
short synthesized note cue. The build adds a looping 120-frame material
animation to bannertool's picture model. The V texture coordinate is
keyframed so the artwork drifts up and down. A build also leaves a flat
picture banner at `build/packaging/banner-flat.bnr`. If needed, select it
with `make cia CIA_BANNER=build/packaging/banner-flat.bnr`.

To supply another original animated CGFX model, wrap it as a CBMD banner and
set `CIA_BANNER`.

```sh
make build/packaging/banner.wav
bannertool makebanner -ci animated.cgfx -a build/packaging/banner.wav -o build/packaging/animated.bnr
make test-cia CIA_BANNER=build/packaging/animated.bnr
```

The model must already contain the animation. Verify its loop and timing on
hardware before distributing it.

## Install and verify

CircleClick uses the provisional homebrew title ID `000400000F8C1700`
(unique ID `0xF8C17`) and product code `CTR-H-CCLK`. CIA installation
requires a homebrew-capable 3DS with custom firmware and a CIA installer.
Check the installed title list before installing. A title ID collision can
replace an existing title. Keep the ID stable after distributing a release
so upgrades replace the previous CircleClick install.

Copy `build/packaging/circleclick.cia` to `/cias/` on the SD card. In
[FBI](https://github.com/Steveice10/FBI), select **SD → cias → circleclick.cia →
Install CIA**. Return to the HOME Menu and unwrap CircleClick.

For updates, close CircleClick, back up `/3ds/circleclick/`, run `make test-cia`
and install the new CIA over the existing title. Both formats share the songs,
Mii profiles and scores in that folder. No uninstall or save migration is
needed. `make deploy` sends a temporary 3DSX through 3dslink and leaves the
installed title unchanged.

The package requests standard 64 MB application mode for original 3DS
hardware and reads and writes the usual `sdmc:/3ds/circleclick` folders.
Back up those folders before testing an update. On an original 3DS, install
the CIA, check the icon, banner and cue in HOME Menu, then launch it. Check the
menu artwork and font, load a song with sound, and exercise wireless
pairing to confirm the installed title can read the bundled manager files.
Repeat a launch from HOME Menu after restarting the console.

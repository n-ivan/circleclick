# HOME Menu CIA

`make cia` builds an installable homebrew title at
`build/packaging/circleclick.cia`. Use `make` for the Homebrew Launcher release.
Both builds share the game code, icon and RomFS. Make compiles the entry point
separately so only the 3DSX offers **Settings → Exit**, even in an emulator.
To close the installed game, press HOME and choose **Close**.

## Debug the installed CIA with Luma3DS

`make cia` keeps optimizations enabled and writes source symbols to
`build/circleclick-cia.elf` on the development machine. Keep that ELF with
the exact CIA you install. The 3DSX has a separate ELF. Rebuilding can
change addresses, so `make gdb-cia` attaches without rebuilding.

1. Launch CircleClick from HOME on a trusted Wi-Fi network. Open
   [Rosalina](https://github.com/LumaTeam/Luma3DS/wiki/Rosalina) with
   **L + D-pad Down + Select**. Under **Debugger options**, enable the debugger.
2. In **Process list**, select **CIRCLICK** (title ID `000400000F8C1700`).
   Note the displayed port, then leave Rosalina.
3. Run `make gdb-cia` with `DS_IP` set in the local `.env`. The default
   port is 4000. Override it with e.g. `make gdb-cia GDB_PORT=4001`.
4. In GDB, use `continue` to run. When the game stalls, press **Ctrl+C**,
   then run `info threads` and `thread apply all bt` to inspect the game
   and audio workers. Some variables may be optimized out.
5. While stopped, run `detach`, then `quit`. Disable the debugger in
   Rosalina before shutting down or rebooting.

Collect baseline FPS and audio underruns before attaching. Halting the
game can drain the audio queue and distort frame timing. For short
stutters, a backtrace captured afterward may miss the slow frame.

## Build

Follow the [CIA setup instructions](dependencies.md#cia-packaging) to install
makerom and run `make test-cia`. Verification uses the same Node.js installation
as the web build.

`test-cia` builds the package and checks its title ID, unencrypted executable
content, native launch logo and its NCCH hash, embedded SMDH and banner, the built-in banner's animation loop, and the
presence of each source RomFS payload. The recipe uses makerom's test target and unencrypted NCCH settings.
It needs no external keys or Nintendo SDK. A retail signature validator
will reject the homebrew ticket, title metadata, and access descriptor.

`test-cia` also checks that both DSP shared memory ranges use uncached
read/write I/O. Keep them under `IORegisterMapping` in the RSF. Using
`MemoryMapping` can leave the CPU reading stale audio buffer status,
causing the playfield to freeze and jump even at 60 FPS.

## Release version

Edit [VERSION](../VERSION) to set the game version for both builds.
Use three decimal numbers without a `v` prefix or leading zeros. The
Settings screen shows the version in the footer of the
upper display. The CIA ticket and title metadata use the same version.
The 3DS stores major and minor in six bits each and patch in four, so
the largest version is `63.63.15`. After patch 15, bump the minor version
and reset patch to zero. Keep the title ID and save format independent.

For a release, choose a version higher than the last published one.
Bump major for incompatible changes, minor for new features or patch for
fixes. Build and test both formats, including an update over the previous
CIA on hardware. For example, to prepare a feature release, run

```sh
echo 0.2.0 > VERSION
make
make test-cia
```

Once the builds pass and the release is ready to publish, run

```sh
tag="v$(cat VERSION)"
git add -- VERSION
git commit -m "Release $tag"
git tag "$tag"
git push origin main "$tag"
```

The [GitHub workflow](../.github/workflows/build.yml) checks that the tag
matches `VERSION` before packaging a release. It publishes `circleclick.cia`
and `circleclick.3dsx` under stable filenames so the existing download links
and FBI QR code continue to work.

## Startup and banner

The HOME Menu displays the CIA's native logo before CircleClick starts.
The 3DSX and CIA both enter the game without an extra splash or delay.
Keep the logo section present. A build without it booted in Azahar but
showed an SD card removal error on hardware, even after a fresh install.

`tools/packaging/circleclick.lz11` is a finished 8 KiB logo for makerom.
It uses the screen layouts and animation data from
[ctr-logobuilder's sample](https://github.com/yellows8/ctr-logobuilder)
with CircleClick's vinyl and wordmark centered on a black 256 × 64 RGB565
texture on the top screen and a blank lower screen. The logo archive has
its own authentication tag. Replacing the artwork requires regenerating
that tag before LZ11 compression and padding. Keep the key and any system
dumps outside version control. Normal builds only need the finished logo.

### Refresh the HOME Menu banner

Normal CIA builds use the checked-in `tools/packaging/circleclick.bnr`.
After changing the vinyl, wordmark, sound cue or animation, run `make banner`
and then `make test-cia`. Commit the refreshed banner with the source changes.
Only regeneration needs [bannertool 1.2.3](https://github.com/carstene1ns/3ds-bannertool),
and ImageMagick 7. Put bannertool in `build/toolchain/` or on PATH,
or pass `BANNERTOOL=/path/to/bannertool`. Use `MAGICK=convert` for ImageMagick 6.

`make banner` builds `build/packaging/banner.png` from `assets/stereo/vinyl.png`
and `assets/stereo/wordmark.png`. The banner includes a
short synthesized note cue. The build adds a looping 120-frame material
animation to bannertool's picture model. The V texture coordinate is
keyframed so the artwork drifts up and down. Regeneration also leaves a flat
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

[Upload with FTP](dependencies.md#deploy-to-a-3ds) or copy
`build/packaging/circleclick.cia` to `/cias/` on the SD card manually. In
[FBI](https://github.com/Steveice10/FBI), select **SD → cias → circleclick.cia →
Install CIA**. Return to the HOME Menu and unwrap CircleClick.

For updates, close CircleClick, back up `/circleclick/`, run `make test-cia`
and install the new CIA over the existing title. Both formats share the songs,
Mii profiles and scores in that folder. No uninstall or save migration is
needed. `make deploy` sends a temporary 3DSX through 3dslink and leaves the
installed title unchanged.

The package requests standard 64 MB application mode for original 3DS
hardware and reads and writes the usual `sdmc:/circleclick` folders.
Back up those folders before testing an update. On an original 3DS, install
the CIA, check the icon, banner and cue in HOME Menu, then launch it. Check the
menu artwork and font, load a song with sound, and exercise wireless
pairing to confirm the installed title can read the bundled manager files.
Repeat a launch from HOME Menu after restarting the console.

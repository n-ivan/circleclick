# Dependencies

CircleClick builds native executables and a browser bundle. The console app uses devkitARM
and libraries compiled for the 3DS. The test executables use the computer's
C++17 compiler. Make keeps their object files in `build/3ds/` and
`build/host/` respectively. The first web build fetches npm packages and may fetch the Emscripten zlib port.

## Console

Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) and its
3DS development group, then install the audio and image portlibs.
Use the package manager from the devkitPro installation. On macOS run

```sh
sudo dkp-pacman -S --needed 3ds-dev
sudo dkp-pacman -S --needed 3ds-mpg123 3ds-libvorbisidec 3ds-libogg 3ds-libjpeg-turbo 3ds-libpng 3ds-zlib
make
```

The Makefile defaults to `DEVKITPRO=/opt/devkitpro` and
`DEVKITARM=$(DEVKITPRO)/devkitARM`. Override them for a custom installation.
The build also uses Make, a shell, `seq` and standard file utilities.

| Component | Role |
| --- | --- |
| devkitARM, libctru | ARM compiler, system services, input, threads and NDSP audio |
| Citro2D, Citro3D | Drawing and GPU resources |
| mpg123, Tremor (libvorbisidec), libogg | MP3 and Ogg Vorbis streaming |
| libjpeg-turbo, libpng, zlib | Artwork decoding and ZIP inflation and checksums for native imports |
| tex3ds, mkbcfnt | Menu textures and font |
| picasso, bin2s | Assemble the Home vertex shader and embed it in the app |
| smdhtool, 3dsxtool | Icon, metadata and final `circleclick.3dsx` |
| 3dslink | Wireless deployment with `make deploy` |

Keep the toolchain and portlibs together under devkitPro's package manager.
Their versions come from the installed environment. To record the versions
used for a build, run `dkp-pacman -Q`. After a toolchain update, run
`make clean`, `make`, the [host tests](testing.md) and the
[hardware checks](../README.md#hardware-playtest). The console also needs
its DSP firmware for audio. See the [README](../README.md).

## Web bundle

Building the 3DSX also runs `make web`. Install Node.js 22.12 or newer
with npm, plus [Emscripten](https://emscripten.org/docs/getting_started/downloads.html).
With the SDK activated, run `embuilder build zlib` to provision its zlib
port before building offline. The Makefile also detects an SDK installed
in `build/emsdk`. Set `EMXX=/path/to/em++` to override the compiler.
This build was tested with Emscripten 7.0.5 and Node.js 25.2.1.

Make runs `npm --prefix web ci --ignore-scripts` when the lockfile changes.
TypeScript checks the manager and Vite bundles the page and classic worker.
Only the worker tests use fflate to create ZIP fixtures. The same C++ importer
and parser are compiled with Emscripten for validation and extraction.
To update a package, run `npm --prefix web install --save-exact package@version`
(add `--save-dev` for build tools), review both manifests and licenses,
and rerun `make test-web` and the browser checks. Generated files live
in `build/web` and `build/romfs/web`.

## Host

`make test` needs Make and a native C++17 compiler such as Apple Clang
or GCC, zlib development headers and POSIX threads. The HTTP tests bind to loopback. Set `CXX` to select a different compiler. Only `make test-images`
needs native JPEG and PNG development libraries. See the
[image test setup](testing.md#image-tests) for macOS.

The test runner uses [doctest v2.4.12](https://github.com/doctest/doctest/tree/v2.4.12).
Its single header and [MIT license](../tests/vendor/doctest/LICENSE.txt)
are checked in so every checkout uses the same version offline. Only the
host compiler searches `tests/vendor`. The app compiles sources under
`source/` and packages assets from `build/romfs/`.

## Updating doctest

1. Review the intended upstream release. Download `doctest/doctest.h` and
   `LICENSE.txt` from the same tag into `tests/vendor/doctest/`, keeping
   their original bytes. The commands below reproduce the current version.
2. Compare the files with upstream and review the diff. Record the new
   tag and checksums here and update [third-party notices](../THIRD_PARTY_NOTICES.md).
3. Run `make clean`, `make test`, `make test-images` and `make`. Commit both
   files and the documentation together.

```sh
tag=v2.4.12
base="https://raw.githubusercontent.com/doctest/doctest/$tag"
curl -fsSL "$base/doctest/doctest.h" -o tests/vendor/doctest/doctest.h
curl -fsSL "$base/LICENSE.txt" -o tests/vendor/doctest/LICENSE.txt
shasum -a 256 tests/vendor/doctest/{doctest.h,LICENSE.txt}
```

Current SHA-256 checksums

```text
94029a7d32da24a56249658147dbd2b33ff0b9ed665295cbbaf19aafff5b0ced  tests/vendor/doctest/doctest.h
0fe0b331fa1513dcce8604ff1fa925f32d1cea17d8aeb1c2471fad40d291adc5  tests/vendor/doctest/LICENSE.txt
```

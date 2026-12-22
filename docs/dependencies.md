# Development setup

Choose the smallest setup for your task. The 3DSX and CIA both include
the wireless manager, so even a console-only build needs the web tools.

| Goal | What to install |
| --- | --- |
| Run `make test` | [Host tools](#host) only |
| Run `make test-images` | Host tools and [native JPEG and PNG libraries](#image-tests) |
| Build or test the wireless manager | Host tools and [web tools](#web-bundle) |
| Build `circleclick.3dsx` | Host tools, web tools and the [3DS toolchain](#console) |
| Build an installable CIA | Everything for the 3DSX plus [makerom](#cia-packaging) |

## Host

Use a Bash or Zsh terminal. The native tests use Make, a C++17 compiler,
POSIX threads and zlib headers. Set `CXX` to choose a different host compiler.

### macOS

Install Apple's Command Line Tools and wait for the installer to finish.
These provide Git, Make, Clang and the macOS SDK.

```sh
xcode-select --install
```

### Ubuntu or Debian

```sh
sudo apt update
sudo apt install build-essential git curl ca-certificates python3 zlib1g-dev
```

### Get the source

```sh
git clone https://github.com/n-ivan/circleclick.git
cd circleclick
make test
```

Run the remaining commands from the repository root. The HTTP tests need
permission to listen on localhost. No console or running FTP server is needed.
For optional test inputs and filters see [Testing](testing.md).

## Web bundle

Install [Node.js](https://nodejs.org/en/download) 22.12 or newer with npm.
On macOS you can use `brew install node` with [Homebrew](https://brew.sh/).
On Linux with [nvm](https://github.com/nvm-sh/nvm#installing-and-updating)
installed, run `nvm install 22 && nvm use 22`.

The following installs the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
version used by [CI](../.github/actions/web/action.yml) under the ignored
`build/` directory. Skip the clone and install steps if you already have a
working SDK. Emscripten uses Python 3 internally. CircleClick needs no pip
packages.

```sh
git clone https://github.com/emscripten-core/emsdk.git build/emsdk
build/emsdk/emsdk install 7.0.5
build/emsdk/emsdk activate 7.0.5
source build/emsdk/emsdk_env.sh
embuilder build zlib
node --version
npm --version
em++ --version
make test-web
npm --prefix web run check
```

Make finds `build/emsdk/upstream/emscripten/em++` automatically. Otherwise
it uses `em++` on PATH. To select another SDK, pass `EMXX=/path/to/em++`
to Make. Source its environment script again in new shells to use SDK
commands such as `embuilder`.

The first build needs network access for npm packages and the Emscripten
zlib port. Make runs `npm ci` in `web/` when the manifests change. Keep npm
optional dependencies enabled for esbuild's platform binary. TypeScript
checks the manager, esbuild bundles the UI and worker, and Emscripten
compiles the C++ importer to WebAssembly. Only tests use fflate to build
ZIP fixtures. The first build also downloads FFmpeg 7.1.1, checks its SHA-256
and compiles the video decoder's libraries in `build/ffmpeg-wasm`. This takes
a minute or more and needs curl, tar with xz support and Make. It repeats only
when `wasm/build_ffmpeg.sh` changes. If `EMXX` is a wrapper command instead
of a path, put `emcc` on PATH too. Generated files go in `build/web` and `build/romfs/web`.

## Console

Install [devkitPro pacman](https://github.com/devkitPro/pacman/releases).
On macOS, run the release's installer package. On Ubuntu or Debian, use
the official installer from a temporary directory.

```sh
(
  set -e
  cd "$(mktemp -d)"
  curl -fsSLO https://apt.devkitpro.org/install-devkitpro-pacman
  chmod +x install-devkitpro-pacman
  sudo ./install-devkitpro-pacman
)
```

On either platform, open a new terminal after installation and return to
the repository root. Install the 3DS development group and port libraries.
Accept the full group when prompted.

```sh
sudo dkp-pacman -Syu
sudo dkp-pacman -S --needed 3ds-dev
sudo dkp-pacman -S --needed 3ds-libvorbisidec 3ds-libogg 3ds-libjpeg-turbo 3ds-libpng 3ds-zlib
make
```

The output is `circleclick.3dsx`. Make uses `/opt/devkitpro` by default.
For a custom installation set `DEVKITPRO` and, if necessary, `DEVKITARM`
(default `$DEVKITPRO/devkitARM`). The build also uses `seq` and standard
shell utilities. See the [hardware playtest](player-guide.md#hardware-playtest)
for console checks. Audio requires DSP firmware on the console.

## CIA packaging

Run `make test-cia` to build and verify `build/packaging/circleclick.cia`.
Use `make cia` for a build alone. The first build uses curl, shasum,
tar and the host compiler to build [makerom at commit 589bdf1](https://github.com/3DSGuy/Project_CTR/tree/589bdf1a817a90a1cbad4c9525280b686e9c8cbb/makerom)
in `build/toolchain/`. On minimal Debian systems install `libdigest-sha-perl`
for shasum. Run `make makerom` to prepare the tool in advance.

Upstream makerom 0.19.0 drops the minor number from the game's
[CIA version](packaging.md#release-version). CircleClick uses the fix from
[Project_CTR PR #173](https://github.com/3DSGuy/Project_CTR/pull/173),
which renames makerom's version macros to avoid a collision with the title
version indices. The [build script](../tools/packaging/build_makerom.sh)
pins the exact commit and checks the archive's SHA-256 before compilation.
To use another build with this fix, pass `MAKEROM=/path/to/makerom` and
check it with `make test-cia`.

The checked-in launch logo and banner are ready for use. Only
[banner regeneration](packaging.md#refresh-the-home-menu-banner) needs
bannertool and ImageMagick.

## Image tests

These use libraries for your computer, separate from the 3DS portlibs.
On macOS with Homebrew, run

```sh
brew install jpeg-turbo libpng
jpeg=$(brew --prefix jpeg-turbo)
png=$(brew --prefix libpng)
make test-images IMAGE_FLAGS="-I$jpeg/include -I$png/include -L$jpeg/lib -L$png/lib"
```

On Ubuntu or Debian, run

```sh
sudo apt install libjpeg-dev libpng-dev
make test-images
```

## Deploy to a 3DS

Connect both devices to the same local network. For a fixed address, add
the following line to `.env` in the repository root, replacing the example
with your console's IP. Git ignores this file.

```text
DS_IP=192.168.1.100
```

- **Homebrew Launcher** — Press **Y** in the launcher to start the netloader,
  then run `make deploy`. Without `DS_IP`, 3dslink tries discovery.
- **Installed game** — Start the console's FTP server on port 5000 and run
  `make deploy-cia` with `DS_IP` set. This uses curl to replace
  `/cias/circleclick.cia` on the SD card. [Install it with FBI](packaging.md#install-and-verify).
- **Debugger** — [Attach GDB with Luma3DS](packaging.md#debug-the-installed-cia-with-luma3ds)
  using the same address and the ELF for the installed build.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| `dkp-pacman` missing | Reopen the terminal after installing devkitPro and check `command -v dkp-pacman`. |
| Missing ARM headers or libraries | Check the devkitPro paths and the full package list under [Console](#console). |
| Missing `em++` or WebAssembly zlib | Activate the SDK, source its environment and rerun `embuilder build zlib`. |
| esbuild binary missing | Run `npm --prefix web ci --ignore-scripts --include=optional` on this machine. |
| HTTP tests fail at `bind` | Allow the test runner to listen on localhost. |
| Stale objects after changing toolchains | Run `make clean`, then rebuild and retest. |

## Dependency reference

| Component | Role |
| --- | --- |
| devkitARM, libctru | ARM compiler, system services, input, threads and NDSP audio |
| Citro2D, Citro3D | Drawing and GPU resources |
| dr_mp3 (vendored), Tremor (libvorbisidec), libogg | MP3 and Ogg Vorbis streaming |
| libjpeg-turbo, libpng, zlib | Artwork decoding and ZIP inflation and checksums for native imports |
| tex3ds, mkbcfnt | Menu textures and font |
| picasso, bin2s | Assemble the Home vertex shader and embed it in the app |
| smdhtool, 3dsxtool | Icon, metadata and final `circleclick.3dsx` |
| 3dslink | Wireless deployment with `make deploy` |

The [dr_mp3 0.7.4 header](../source/audio/vendor/dr_mp3.h) is pinned to
[aec2dd2](https://github.com/mackron/dr_libs/blob/aec2dd20667f54acfdb66031217df6d240f56c52/dr_mp3.h).
`Mp3Decoder.cpp` uses the decoder's internal frame scanner to seek without
synthesizing the entire intro. When updating the header, check seeking
against linear playback and test preview switching on an original 3DS.

Keep the toolchain and portlibs together under devkitPro's package manager.
Their versions come from the installed environment. To record the versions
used for a build, run `dkp-pacman -Q`.

To update a web package, run `npm --prefix web install --save-exact package@version`
(add `--save-dev` for build tools), review both manifests and licenses,
and rerun `make test-web` and the browser checks.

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

# Working on CircleClick

CircleClick is an offline C++17 rhythm game. Target 60 FPS on the original
3DS. Treat New 3DS speedup as a bonus. Preserve all three input modes, 2D
play and the physical depth slider. See the [roadmap](ROADMAP.md) for scope.

## Where changes belong

- `source/core/Application.cpp` runs the frame loop. The application owns
  session state. Keep rendering read-only and update gameplay once per
  frame even when drawing both eyes.
- Keep parsing, judgments, coordinates and input decisions portable in
  `source/beatmap`, `source/gameplay` and `source/input`. Keep hardware
  reads at the boundary. Prefer declarations in headers and definitions
  in corresponding implementation files.
- Drive judgments from the [audio clock](docs/sound.md). Avoid waiting
  for a decoder or reading SD files in the render loop. Check rapid
  Home → Play → Home transitions after changing music or [artwork](docs/cache.md).
- Keep [Mii saves](docs/progression.md) keyed by identity. Guest sessions
  must leave saved players unchanged. Each difficulty ranks one best clear
  per Mii. Songs, [skins](docs/skins.md) and artwork are [shared](docs/storage.md).
- For [wireless transfer](docs/wireless.md), keep the browser worker and
  device stream format compatible. Exercise the actual WASM importer.
  Keep real libraries, saves, credentials and generated bundles out of Git.

## Build and verify

Use the [dependency guide](docs/dependencies.md) for devkitPro, portlibs,
Node and Emscripten. Run commands from the repository root.

| Command | What to check |
| --- | --- |
| `make` | Builds `circleclick.3dsx` with the web bundle and RomFS |
| `make test` | Native logic and HTTP tests. The server suite needs loopback access |
| `make test-images` | Artwork and textures. See [macOS flags](docs/testing.md) |
| `make test-web` and `npm --prefix web run check` | WASM, browser worker and TypeScript |
| `make test-cia` | Optional [HOME Menu package](docs/packaging.md). Also install and boot in an isolated test profile |

Write [behaviour tests](docs/tests.md) for outcomes a player would notice.
Prefer input sequences, recovery and timing boundaries over assertions
about internal flags or call counts. Check `HOST_SOURCES` when adding portable
code. For preview regressions use `make test TEST_ARGS='--test-case=*rapid*'`.

Use a disposable Azahar SD root and verify the running title and profile
before sending input. Keep emulator evidence separate from [hardware
checks](docs/console.md), especially stereo comfort, sleep, Wi-Fi and timing.
For requested hardware deployments, use the Homebrew Launcher netloader
(Y), then `make deploy`. Optional `DS_IP` belongs in the ignored `.env`.
Confirm the app boots after transfer. See the [hardware playtest](README.md#hardware-playtest).

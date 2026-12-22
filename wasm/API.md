# Browser importer API

Run from the repository root with Emscripten and its zlib port available.

```sh
em++ -std=c++17 -O2 -Isource wasm/Importer.cpp wasm/Video.cpp source/storage/Import.cpp \
  source/storage/Files.cpp source/beatmap/Beatmap.cpp source/beatmap/BeatmapParser.cpp \
  source/gameplay/Slider.cpp source/gameplay/Difficulty.cpp \
  --use-port=zlib -sMODULARIZE=1 -sEXPORT_NAME=createImporter \
  -sEXPORTED_FUNCTIONS=_cc_prepare,_cc_pixels,_cc_encode -sEXPORTED_RUNTIME_METHODS=FS,ccall,HEAPU8 \
  -sFORCE_FILESYSTEM=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web,worker,node \
  -o build/importer.js
```

Ensure the output directory exists and serve `importer.js` and `importer.wasm`
together. This produces a classic script for `importScripts("importer.js")`
in a worker. Keep the build single-threaded. The Node environment in the
command also allows testing the emitted importer with `require()`. With the web
dev dependencies installed, run `node wasm/test_importer.cjs build/importer.js`
to exercise the compiled adapter with in-memory fflate ZIP fixtures.

In the worker, create a private MEMFS directory and write the original archive
under its original `.osz` basename. Pass the absolute paths of that file and a
separate output directory to the synchronous adapter.

```js
const importer = await createImporter();
const { FS, ccall } = importer;
FS.mkdirTree("/job/input");
FS.writeFile("/job/input/Example.osz", archiveBytes);
const result = JSON.parse(ccall("cc_prepare", "string",
  ["string", "string", "number", "number"],
  ["/job/input/Example.osz", "/job/songs", 1, 1]));
```

The final two arguments are `skipVideo` and `skipStoryboard` in that order.
Pass 1 to filter and 0 to keep each asset type. The importer creates the output
directory when needed. A successful call returns this shape.

```json
{
  "songDirectory": "/job/songs/Example",
  "title": "Track title",
  "artist": "Artist name",
  "chartCount": 2,
  "artworkPaths": [
    "/job/songs/Example/background.jpg",
    "/job/songs/Example/art/alternate.png"
  ],
  "videoPaths": []
}
```

The chart count covers root-level osu!standard charts with usable audio, as
determined by the shared importer. Title and artist come from the first such
chart in ZIP directory order and may be empty. Artwork paths are absolute,
unique paths to existing referenced background files for those charts. The
worker can read or overwrite the artwork at those paths, then send the
contents of `songDirectory` using the [wireless transfer format](../docs/wireless.md#transfer-format).
Use the original archive basename as the upload name.

`videoPaths` similarly identifies distinct existing movie references. With
videos enabled, the page seeks a muted local video element at 15 or 30 fps
and sends one canvas frame at a time to the worker. Copy RGBA8 pixels into
`HEAPU8` at `_cc_pixels()`, then call `_cc_encode(layout)` and consume the
result before encoding the next frame. Layout 0 is 256×128 (16 KiB), 1 is
512×256 (64 KiB) and 2 is 400×240 (48,000 bytes). Benchmark packs use
layouts 0 and 1. Both pointers belong to the module.
The [CCV2 packing and file naming](../docs/wireless.md#video-backgrounds)
are handled by the worker; `cc_prepare` alone never transcodes files.

Failure returns `{"error":"message"}`. The adapter owns its return string
until the next call. The worker owns its MEMFS inputs and successful outputs.
Remove the job files after packaging or failure, or discard the module instance.

MEMFS uses case-sensitive UTF-8 names and reserves `__proto__`. Archive member
names must be valid UTF-8 and chart asset references must match the stored casing. The shared limits are
1 GiB for the input archive, 512 MiB of extracted files, and 4,096 ZIP entries.
MEMFS does not apply the SD free-space reserve. Available browser memory can
limit the practical archive size.

## Video decoder

`Decoder.cpp` is a separate module built by `make web`, so ordinary imports
never download it. The page serves `decoder.js` and a gzipped `decoder.wasm.gz`,
which the worker unpacks. Create one instance per movie:

- `cc_open(data, size)` reads a whole movie from memory, which must stay
  allocated. It returns the duration in milliseconds or a negative error.
- `cc_frame(seconds, layout)` returns the ETC1 texture of the frame on screen at
  that time, or null. Times must not decrease. Layouts match `cc_encode`.

Change formats in [build_ffmpeg.sh](build_ffmpeg.sh). Keep `--enable-gpl` and
`--enable-nonfree` off, because the game's builds ship the result.

# Wireless transfer

Open **Settings → Storage → Wireless transfer** from Home. Leave the screen
open and type the full HTTP address, including the port, into a browser on
the same trusted Wi-Fi network. Enter the six digits shown on the 3DS.
The console serves the entire page locally. You need no desktop app, FTP
server or internet connection.

Use a trusted network. HTTP carries the pairing code, session token and
files without encryption. Anyone who obtains the token can manage this
library while the session is open. Never forward this port to the internet.
The console checks the requested host and browser origin, limits pairing
to five attempts per 30 seconds and requires the session token for library
requests, including artwork. The tab can remember the token across reloads.
**B** or **Stop** ends access for every tab and refreshes the song list,
storage usage and artwork cache. Starting again generates fresh credentials.
Closing a browser tab alone leaves the console listening.

The 3DS shows when a browser has paired, the song or skin being received and
how far it has got, how many have been added and whether the last one was
added, already there or failed. It can't tell whether a paired tab is still
open. While one is being received, **B** or **Stop** asks before stopping, and
it is not saved.

After pairing, a connecting screen stays up until the song list arrives. If
the console can't be reached, choose **Try again** or **Enter a new code**.

## Manage songs and skins

- **Library** shows installed folders. Search, sort, switch between cards
  and a list, or open a song to inspect difficulties and import issues.
  Review the names in the confirmation before deleting anything. Chart
  deletion leaves shared files. Song deletion removes the whole folder,
  including any extra files in it. Records and settings stay on the card.
- **Import** sends local `.osz` files. Drop them anywhere on the page or
  choose them. Each song stays in one row while it is read, sent and
  installed. **Settings** on a row changes only that song, and **Use for all
  songs** copies its choices to every song you haven't sent yet. By default
  videos and standalone `.osb` scripts are left out and large artwork is
  shrunk. The video and storyboard choices appear only when the archive
  contains one. Shrinking scales JPEG and PNG backgrounds to fit 800 × 480
  and keeps the original when conversion fails or saves no bytes.

  **Send** works before every song is ready. Each one uploads as soon as it
  has been prepared. Keep the tab open until they say **Installed**. You can
  cancel, retry or add more songs meanwhile. If the connection drops after
  upload, refresh Library before retrying. The console might already have
  installed the song. An existing destination folder is never overwritten.

  `.osk` [skins](skins.md) go in the same list and have no settings. Only the
  files CircleClick can use are sent, and images keep their original size.
  Once a skin is installed, choose or delete it on the 3DS in
  **Settings → Gameplay → Skin**.
- **Storage** shows SD usage and lets you clear cached artwork or remove
  old archives from the SD Import folder. Deleting an archive leaves its
  installed songs intact. Bulk actions run sequentially. Earlier successful
  deletions remain in effect if a later operation fails.

## Video backgrounds

On **Import**, add the original `.osz`, open its **Settings** and choose a
**Video background** quality. The row shows the actual size once the movie is
converted. The sizes below assume every frame changes completely.
Reusing unchanged tiles reduces both transfer and storage by a content-dependent amount.

| Quality | Resolution | Video fps | Approx. maximum MiB/min |
| --- | --- | ---: | ---: |
| Saver | 256×128 | 15 | 14.1 |
| Balanced | 256×128 | 30 | 28.1 |
| Native | 400×240 | 30 | 82.6 |
| Large | 512×256 | 30 | 112.5 |

Try one song first. The worker converts the movie in the first quoted
`Video` or `1` event per difficulty, and each shared movie once. This runs
locally, without WebCodecs, HTTPS or external services. You can send other
songs while a movie converts. An already installed folder isn't overwritten.

The worker decodes with [its own FFmpeg build](../wasm/API.md#video-decoder),
downloaded from the console (about 1.4 MB) the first time a song needs it. It
opens H.264, MPEG-1/2/4, DivX, Xvid, FLV, WMV, VP6, VP8, VP9 and Theora movies
in any browser, even in a hidden tab. If it can't open one, such as HEVC or
AV1, the row says the video can't be converted and you can still send the
charts with still artwork.

The worker sends `movie.ext.ccv` **instead of** the referenced `movie.ext`.
The original `.osz` is untouched. Frames are cropped to 400:240 before
scaling and carry no audio. Direct SD imports don't perform this conversion;
keeping an original movie alone won't enable playback. The prepared song
must fit in 512 MiB, with at most 65,535 frames per video.

CCV2 begins with `CCV2ETC1`, little-endian width (u16), fps (u8), a zero
byte, frame count (u32) and one u8 sector count per frame, padded to 512
bytes. Height follows from width. Frame zero and every eighth frame are full
ETC1 images. Full records contain 8×8 tiles in PICA order, padded to a
sector boundary. Shorter records start with one bit per tile (low bit first,
rounded up to whole bytes), then 32 bytes per changed tile in order, then
sector padding. Changes are relative to the preceding decoded frame. The
reader expands Native's row stride to 512 pixels off the render thread.
Legacy `CCV1ETC1` files (512-byte header, raw 256×128 ETC1 at 15 fps) still play.

## How an install works

A browser worker runs the [shared importer](../wasm/API.md) in WebAssembly.
It validates each archive and keeps a small preview. Ordinarily the worker
prepares the selected file again when its turn comes. For video conversions
the page instead retains the prepared transfer blob to avoid encoding twice.
Each song travels in one HTTP request.
The file list comes first, followed by the uncompressed file contents.
Transfer size can exceed the compressed archive size.

The 3DS checks paths, sizes, duplicate destinations and available SD space
before writing. It writes each file directly into a temporary folder under
`Songs`, or `Skins` for an `.osk`, checking CRC32 as the data arrives. Only the extracted files,
directory allocations and the usual 16 MiB reserve need to fit on the SD
card. No second copy or temporary ZIP is required.

**Finalizing…** means the browser has sent the last byte and is awaiting
confirmation. The console finishes pending writes, checks for a supported
chart with audio, or for an image a skin can use, and renames the folder into place. On a failed checksum
or interrupted transfer it removes the partial files. The standalone
[SD importer](import.md) still reads local archives as before.

### Library listing

The song list reuses the charts the game loaded for its own menu, so opening
the page doesn't read every `.osu` file again. Only charts the game hasn't
loaded, such as new imports, and charts whose size changed are read, once per
session. File sizes come from the directory listings. On the console, asking
for them one file at a time is much slower.

### Transfer format

`POST /api/install?name=<encoded .osz or .osk basename>` takes a binary body
with a known length. The extension decides between `Songs` and `Skins`. All integers are unsigned and little-endian.

1. Four ASCII bytes `CCS1` followed by a 32-bit file count (1–4,096).
2. One record per file with a 16-bit path length, 32-bit file size, 32-bit
   CRC32 and the UTF-8 path relative to the song or skin folder (1–768 bytes).
3. A 32-bit CRC32 covering all preceding bytes, including the magic and count.
4. The file bytes in record order, up to 512 MiB total, with no padding.

Checksums use zlib CRC32 over the prepared bytes, including any optimized
artwork. They catch accidental corruption. They do not authenticate a sender.
Reload the manager after updating the console so the browser uses the same
transfer format.

Use a modern browser with WebAssembly and workers. Very large archives can
exhaust browser memory. Filenames need UTF-8 and case-matched references
in the browser. The normal SD importer remains available independently.
If the page won't connect, check whether the router isolates Wi-Fi clients,
reopen Wireless transfer and use the current address and code.

## Local development

Run `make manager` and open `http://127.0.0.1:8181/` with code `123456`.
This loopback-only tool uses the same server and assets, with fixed test
credentials and a persistent disposable library at `build/manager-library/`.
Use copies of test songs only. Press Ctrl-C to stop it. See
[dependencies](dependencies.md) and [testing](testing.md) for setup and checks.

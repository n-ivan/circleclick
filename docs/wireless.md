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

## Manage music

- **Library** shows installed folders. Search, sort, switch between cards
  and a list, or open a song to inspect difficulties and import issues.
  Review the names in the confirmation before deleting anything. Chart
  deletion leaves shared files. Song deletion removes the whole folder,
  including any extra files in it. Records and settings stay on the card.
- **Import** accepts one or more local `.osz` files. Choose filtering and
  artwork options and review the sizes before sending. Video files and
  standalone `.osb` scripts are skipped by default. Artwork optimization
  scales down large JPEG and PNG backgrounds to fit 800 × 480 and keeps
  the original when conversion fails or saves no bytes.
- **Transfers** shows progress, cancellations and retries. Keep the tab
  open until installation completes. If the connection drops after upload,
  refresh Library before retrying. The console might already have installed
  the song. An existing destination folder is never overwritten.
- **Storage** shows SD usage and lets you clear cached artwork or remove
  old archives from the SD Import folder. Deleting an archive leaves its
  installed songs intact. Bulk actions run sequentially. Earlier successful
  deletions remain in effect if a later operation fails.

## How an install works

A browser worker runs the [shared importer](../wasm/API.md) in WebAssembly.
It validates each archive and keeps a small preview. The worker prepares
the selected file again when its turn comes so a large queue doesn't keep
every unpacked song in memory. Each song travels in one HTTP request.
The file list comes first, followed by the uncompressed file contents.
Transfer size can exceed the compressed archive size.

The 3DS checks paths, sizes, duplicate destinations and available SD space
before writing. It writes each file directly into a temporary folder under
`Songs`, checking CRC32 as the data arrives. Only the extracted files,
directory allocations and the usual 16 MiB reserve need to fit on the SD
card. No second copy or temporary ZIP is required.

**Finalizing…** means the browser has sent the last byte and is awaiting
confirmation. The console finishes pending writes, checks for a supported
chart with audio and renames the folder into place. On a failed checksum
or interrupted transfer it removes the partial files. The standalone
[SD importer](import.md) still reads local archives as before.

### Transfer format

`POST /api/install?name=<encoded .osz basename>` takes a binary body with
a known length. All integers are unsigned and little-endian.

1. Four ASCII bytes `CCS1` followed by a 32-bit file count (1–4,096).
2. One record per file with a 16-bit path length, 32-bit file size, 32-bit
   CRC32 and the UTF-8 path relative to the song folder (1–768 bytes).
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

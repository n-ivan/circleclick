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
every unpacked song in memory. It sends a ZIP with stored entries, so the
transfer can be larger than the original compressed file. The console
streams it to `.wireless` under the app directory and uses the native
[importer](import.md) to validate and publish it under `Songs`. Leave
room for both copies and the 16 MiB SD reserve. Wireless uploads don't
leave an archive in `Import`.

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

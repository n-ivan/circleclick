# Storage

From Home, open **Settings** and select **Storage**. Tap the tab or use
L/R to reach it, and again to move on to the next tab. B returns to Home.
Storage is unavailable from Pause. Menu music stops
while Storage is open and follows the saved pause setting when you leave.

The CIA and development 3DSX share `sdmc:/circleclick/`. Both start fresh
when this folder is absent. Neither reads or migrates older app folders.
Uninstalling the CIA leaves this directory on the SD card.

Only saved Miis can open Storage. Scores and settings reflect the active Mii. Songs, archives and cached artwork are shared, so deleting a song affects all players.

The top screen shows a usage bar for songs, [skins](skins.md), artwork, scores, settings and the Import folder, plus available SD space.
File totals are the sum of file sizes, while free space comes from the
SD filesystem. An unavailable reading is labelled explicitly.

- **[Wireless transfer](wireless.md)** opens a temporary browser manager on trusted Wi-Fi.
- **Import songs and skins** opens the [manual importer](import.md).
- **Manage songs** lists songs and their difficulties from largest to
  smallest. Song sizes include audio, artwork and nested assets.
  Difficulty sizes are for the chart files. A song is marked **Broken**
  when it contains an invalid or unsupported chart, or a chart whose
  referenced audio is missing or empty. The check parses each chart and
  checks its audio file. Audio decoding still happens during playback.
- **Artwork cache** offers RAM only and 16, 32, 64, 128 or 256 MB.
  Use Left/Right or tap either side of the limit. **Clean unused cache**
  removes artwork that is no longer used and enforces the current limit.
  **Clear artwork cache** removes the cached artwork so the app can
  rebuild it as needed. Both actions ask for confirmation.
- **Reset and delete** holds the three actions below.
  **Reset settings** restores and saves defaults, including the cache
  limit, controls and volume. **Reset scores** clears all chart records
  and lifetime statistics. Favourites and settings are kept when scores
  are reset.
- **Delete all app data** defaults to Cancel. Confirming removes the entire
  `Songs`, `Skins`, `players` and `cache` directories and the last player selection
  for both builds. The game returns to player selection. The `Import`
  inbox and unrelated files at the app root stay on the card. Back up
  anything you want to keep before confirming.

Use Up/Down or swipe the list to browse, L/R to move by a page, and A
or a tap to open a song. In a song, select a difficulty and press A
or X, or tap **Delete difficulty**. Use X or **Delete song** on the song list
to remove a whole song folder. The confirmation shows the selected item
and starts on **Cancel**. Deleting a difficulty keeps the folder and
shared assets. Both deletion options keep scores and favourites. A
partial deletion refreshes the library and reports that the operation
did not complete.

Settings saves keep a fallback during file replacement. A complete
score reset writes both profile slots so recovery cannot restore the
previous scores. If the second write fails, the game reports the reset
and backup failure separately. Retry the reset to update the backup.

## Import integration

The music decoder and artwork worker stop before storage management begins.
The app rescans the shared song library after import and refreshes the
displayed usage. `.osk` files go to `Skins` through the same importer.

## Verification

Run the focused host tests with disposable fixtures under `build/`.

```sh
make test TEST_ARGS='--source-file=*storage.cpp'
```

On a disposable SD image, verify the Home-only entry, silent Storage
screens, default-cancel confirmations, both cache actions, and an
import into an empty library. Check that deleting a difficulty preserves
shared audio and that reinstalling the chart at its original path
restores access to its score.

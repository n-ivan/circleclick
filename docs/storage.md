# Storage

From Home, open **Settings** and select **Storage**. Tap the tab or use
L/R to reach it. Storage is unavailable from Pause. Menu music stops
while Storage is open and follows the saved pause setting when you leave.

Only saved Miis can open Storage. Scores and settings reflect the active Mii. Songs, archives and cached artwork are shared, so deleting a song affects all players.

The top screen shows a usage bar for beatmaps, artwork, scores, settings and the Import folder, plus available SD space.
File totals are the sum of file sizes, while free space comes from the
SD filesystem. An unavailable reading is labelled explicitly.

- **Artwork cache** offers RAM only and 16, 32, 64, 128 or 256 MiB.
  Use Left/Right or tap either side of the limit. **Clean unused cache**
  removes artwork that is no longer used and enforces the current limit.
  **Clear artwork cache** removes the cached artwork so the app can
  rebuild it as needed. Both actions ask for confirmation.
- **[Wireless transfer](wireless.md)** opens a temporary browser manager on trusted Wi-Fi.
- **Manage beatmaps** lists folders and difficulties from largest to
  smallest. Folder sizes include audio, artwork and nested assets.
  Difficulty sizes are for the chart files. A folder is marked **Broken**
  when it contains an invalid or unsupported chart, or a chart whose
  referenced audio is missing or empty. The check parses each chart and
  checks its audio file. Audio decoding still happens during playback.
- **Reset settings** restores and saves defaults, including the cache
  limit, controls and volume. **Reset scores** clears all chart records
  and lifetime statistics. Favourites and settings are kept when scores
  are reset.

Use Up/Down or swipe the list to browse, L/R to move by a page, and A
or a tap to open a folder. In a folder, select a difficulty and press A
or tap **Delete chart**. Use X or **Delete folder** on the folder list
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

**Import songs** in the Storage overview emits `Action::Import`.
`Application::choose()` has a placeholder case for the importer. The
music decoder and artwork worker have stopped by the time that action
can be selected, and background scheduling stays off while Storage
remains open.

After import completes, call `Application::refreshLibrary()` while on
the main thread. It rescans `Songs` and rebuilds the menu groups. A newly populated
library starts on its first song even when it was empty at launch. To
reindex artwork immediately, call `renderer.manageCache(controls.cacheMiB,
false)` after the rescan, followed by `refreshStorage()` from inside
`Application` to update the displayed sizes. Leave `menu.page` on
`Page::Storage` to return to the existing Storage view.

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

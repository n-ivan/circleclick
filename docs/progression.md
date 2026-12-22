# Local progression

From the Library, select a difficulty and press **Y** or tap **Records**. It has
four tabs. **My scores** opens first and shows the active player's ten highest
clears for that difficulty, sorted by the score shown on Results and then by
accuracy. Exact ties keep the earlier attempt ahead. **Miis** shows each
player's highest saved clear, using the same order; exact ties between players
use Mii ID. Guest runs never appear there. **By mods** shows the best clear for
each exact mod combination. NM means no mods. Results compares a run with both
the previous overall best and the previous best for the same combination.
**Collections** is described below.

Use **L/R** or tap a tab to switch views. Use D-pad up/down or tap a row to
inspect it. D-pad left/right and the arrow buttons move between pages.
**B** goes back. These controls also work in **Stats** from Home.

## Collections

Open **Collections** from Records and press **Y** or tap **New** to name a
collection. Open it and choose **Add selected song** to save the song that
was highlighted in the Library. A song's membership covers all its
difficulties. Open a different collection to add the same song there too.
**Favourites** works as a built-in collection; R in the Library adds or removes
the selected song.

Choose **Show in Library** to filter the Library, then use search or
the usual play-status filter to narrow it further. Collections marks the one
the Library is showing. Choose **All songs** there to clear Library filters. Collections can be renamed or deleted.
Select a saved song within a collection to remove it, including songs whose
files are currently missing. Deleting and removing ask first, with **Cancel**
selected; move to **Delete** or **Remove** and press **A**, or tap it. Removing a membership or collection keeps the beatmap files.
Names can use up to 28 characters. ASCII letters ignore case when checking
for duplicate names. Each profile can hold 32 named collections of 256 songs each.

## Lifetime stats

**Overview** shows accumulated play time, accuracy across judged objects,
clears and combo records. **History** keeps the latest 100 attempts, newest
first, with the difficulty, result, mods and time played. **Achievements**
shows eight lifetime milestones and current progress. Failed attempts
contribute to history and lifetime totals. Progression counts manual attempts with at least one judged object.

## SD card saves and reset

Progression uses alternating checksummed profile slots under
`sdmc:/circleclick/players/<id>/`. The app chooses the newest valid generation and can
fall back after an interrupted write. Files have an 8 MiB payload limit.
The Library keeps chart records by chart path and collection membership by
audio path, so restoring a song at its previous path also restores the link
to its progression.

Home shows the name returned by the system Mii picker. Select the same
Mii again after a rename to refresh its name. The folder ID comes from
the Mii's origin system and Mii ID. Each folder holds an identity file
for the shared leaderboard. The last selected Mii is remembered separately
in `last-player` at the app root. Guest sessions leave this choice alone.
The old unlinked profile is ignored.

**Settings → Storage → Reset scores** clears both score views, history,
lifetime totals and achievements. It keeps favourites and named collections.
A complete reset replaces both slots so fallback also sees the reset.

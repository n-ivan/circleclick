# Native import

Put an `.osz` archive in `sdmc:/circleclick/Import` on the 3DS.
`Import::scanArchives(directory)` creates the folder if needed and returns sorted
paths for regular files with an `.osz` or `.osk` extension, ignoring extension case.
`sdmc:/circleclick/Songs` is the destination. Host callers can pass their own
directories.

Call `Import::importArchive()` from a worker with one `Import::Progress` per
call. The UI can read `phase` and `completed` atomically and set
`cancelRequested` at any time. `completed` reports retained bytes and file
completion on a scale of 0 to `Progress::total` (10,000). Inspection starts at
zero, and successful publication reaches 10,000. Cancellation is checked
between entries, during extraction, and before publication. Once the rename
starts, publication can finish. Join the worker before reading its result.
On `Status::Imported`, refresh the library and queue artwork using the final
`songDirectory`. The archive stays in Import for every outcome.

The archive's filename stem becomes the folder name in Songs. An existing
folder or file with that name is reported as `Status::Duplicate`, including
ASCII case variants. Renamed archives and charts with matching metadata in
other folders use distinct destinations.

Import accepts single-volume ZIP32 archives with stored or deflated entries.
Limits are 1 GiB per archive, 512 MiB of retained data, 4,096 ZIP entries,
8,192 paths including implicit directories, 16 path components per entry,
and 768 bytes per ZIP entry name with 255 bytes per component. Put `.osu`
charts at the archive root, with assets at the paths referenced by the charts.
At least one chart must load through the library's osu!standard parser and
reference a nonempty regular MP3 or Ogg file in the staged song. This check
verifies the referenced file exists. Audio decoding happens during playback.

`skipVideo` omits files ending in `.3gp`, `.asf`, `.avi`, `.ccv`, `.flv`, `.m2ts`,
`.m4v`, `.mkv`, `.mov`, `.mp4`, `.mpeg`, `.mpg`, `.mts`, `.ogv`, `.webm`
or `.wmv`. `skipStoryboard` omits standalone `.osb` scripts. Both options
ignore extension case. Embedded events in `.osu` charts and shared assets
such as images and samples are preserved.

An `.osk` [skin](skins.md) passes the same checks and publishes to
`sdmc:/circleclick/Skins`. Only `skin.ini` and the PNGs CircleClick can draw
are kept, and at least one of them must be usable. Pass the Skins directory
when `Import::isSkin()` is true.

Extraction starts in a hidden `.cc-import-*` directory inside Songs and
publishes by rename after CRC, chart and audio validation. Absolute and
traversing paths, file aliases, links, special entries, overlapping records
and encrypted archives are rejected. Import checks for enough free space
for the retained files and a 16 MiB reserve, then checks the reserve again
before publication. A failed or cancelled import removes its staging files.
If power is lost or the app crashes during extraction, a staging directory
can remain hidden from the library. CircleClick removes these at the next
launch, before an import or wireless transfer can start. Only real directories
directly inside Songs or Skins named `.cc-import-` plus an import number (0 to 4095)
are deleted. A leftover that cannot be deleted stays in place and does not
stop the app from starting.

Host builds use zlib and support macOS and Linux filesystems with exclusive
rename. The 3DS build uses its existing zlib portlib. Run the focused host
tests with `make test TEST_ARGS='--test-case="Native import*"'`.

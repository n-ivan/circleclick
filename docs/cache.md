# Artwork cache

CircleClick stores decoded backgrounds in `/3ds/circleclick/cache/backgrounds/`.
The default disk budget is 64 MiB. Supported budgets are RAM only (0),
16, 32, 64, 128 and 256 MiB. An optional field in the existing `v1`
controls file stores the budget. Older controls files and invalid
values use the default.

Each entry holds a GPU-ready texture of about 256 KiB. Difficulties
that use the same background path share an entry. The budget charges
each entry by its size rounded up to the SD allocation unit. Before
writing a new texture, the cache checks for its allocation plus one
cluster for directory growth, leaving a 16 MiB reserve. When the disk
cache is unavailable or full, artwork can still be decoded into RAM.

Foreground writes evict the least recently read or written disk
entry when they need space. This order survives restart. Existing
textures from earlier versions are accepted and use file modification
order until they are read or replaced. The cache validates the source
size, modification time and first KiB, then checks the texture
checksum on reads. A failed read falls back to decoding the original.

Home prioritizes the current song and its neighbors. After two seconds
of uninterrupted idle time, it considers at most one other background
per second. This work stays off the drawing thread, uses one temporary
texture in RAM, and yields to requested artwork, navigation or audio
underruns. It uses otherwise free disk budget without evicting entries.
RAM-only mode disables this extra work while keeping the regular RAM
texture cache and nearby prefetch.

Startup reindexes the cache against the current song library, removing
orphaned entries, entries with stale source metadata and interrupted
write files before enforcing the budget. Switching to RAM only removes
the generated disk entries. Cache cleanup never descends into other
directories or changes song files or saves.

`Renderer::suspendArtwork()` cancels and joins active artwork work and
invalidates the in-memory artwork queue. Call it before changing the
song list or removing songs. `Renderer::manageCache(limitMiB, clear)`
also suspends artwork, then reindexes against the current songs and
applies the requested limit. Passing `true` removes all generated
disk entries. The method reports success or failure and the normal
artwork update can resume with the requested budget after success.
The caller persists the selected limit through `Controls`.

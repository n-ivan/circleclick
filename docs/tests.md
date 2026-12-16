# Host test expectations

Run `make test` for logic and `make test-images` for artwork. See
[testing.md](testing.md) for dependencies, filters and optional chart inputs.
Check the case count when filtering. The chart smoke case runs when you
pass local `.osu` paths and checks that the library can select each supplied
difficulty before simulating play.

- Drive menu behavior with buttons and touch. Check which chart can play,
  which settings action fires and which selection survives navigation.
- Supply slider aim and input times independently of the event list. Check
  combo and grades through ticks, repeats, early release and tail grace.
  Finish the spinner successfully when checking its exclusion from hit timing.
- Check which artwork gets requested, retained and evicted. Judge fade
  reversal by the change in opacity and by when the outgoing image can
  be evicted. Check rendered slider geometry at its endpoints and along
  the path.
- Observe track identity and preview mode on the stream double. Allow
  updates for a pending transition to settle, and check that no stale
  track starts while shutdown is blocked.
- Corrupt disposable save and cache data under `build/`. Check the
  recovered profile and the texture bytes returned after a cancelled
  write. Check that artwork decodes throughout the active texture area,
  including images whose pixels are all black.

Host tests use synthetic inputs and read optional chart and artwork files.
Console frame pacing, audio output and stereoscopic comfort require a
hardware playtest.

# CircleClick

Native Nintendo 3DS rhythm practice. Press START, then D-pad Left or Right
to change modes without resetting the score. Press START again to resume.

| Mode | Target screen | Hit action |
| --- | --- | --- |
| Tablet (default) | Top | Aim on the bottom screen and press a hit button |
| Touch | Bottom | Tap the target; lift between hits |
| Hybrid | Bottom | Aim on the target and press a hit button |

Mode and button changes save to `sdmc:/3ds/circleclick/controls.cfg`.

## Rhythm practice

The default 30-second chart starts with four count-in beats at 120 BPM.
Hit the numbered targets as the outer ring reaches the inner circle.
The next target is mint. Hits within 50, 100 or 150 ms award 300, 100
or 50 points respectively. A missed note breaks the combo. Accuracy is
points earned divided by the maximum for judged notes.

At results, A retries and B exits. During play, START pauses; press SELECT
while paused to switch between the chart and untimed target practice.
If audio is unavailable, the chart uses a silent clock. Check for
`sdmc:/3ds/dspfirm.cdc` on the console if silent mode appears.

## Build

Install devkitPro's 3DS toolchain with libctru, Citro2D and Citro3D.
Run `make` to build `circleclick.3dsx`. Run `make test` with a native C++17
compiler to exercise the coordinate mapping and practice session.

For wireless deployment, open the Homebrew Launcher netloader with Y and
run `make deploy`. Optionally set `DS_IP=192.168.1.100` in a local `.env`
using the console's address. Without it, 3dslink uses discovery.

## Hardware playtest

1. Press START then SELECT for free practice. In Tablet mode, touch each corner.
   The top cursor should follow within the centered
   playfield, 40 pixels in from either side. Lift to freeze it.
2. Aim at the mint target and press L or D-pad Right. A hit moves the
   target; a miss flashes red and leaves it in place. Holding a button
   should not repeat. In Hybrid, repeat on the lower screen. In Touch,
   verify that dragging onto a target and pressing buttons do not score.
3. Press START to pause. Use X or Y, then an unused button, to change
   either binding in Tablet or Hybrid. START resumes, A restarts and B exits
   from the pause menu.
4. Toggle SELECT during play to check average FPS, frame time and free
   linear memory. Check for stable 60 FPS and responsive aim on original
   hardware before moving on to the timed practice chart.

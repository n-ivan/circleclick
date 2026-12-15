# CircleClick

Native Nintendo 3DS target practice. Press START, then D-pad Left or Right
to change modes without resetting the score. Press START again to resume.

| Mode | Target screen | Hit action |
| --- | --- | --- |
| Tablet (default) | Top | Aim on the bottom screen and press a hit button |
| Touch | Bottom | Tap the target; lift between hits |
| Hybrid | Bottom | Aim on the target and press a hit button |

Mode and button changes save to `sdmc:/3ds/circleclick/controls.cfg`.

## Build

Install devkitPro's 3DS toolchain with libctru, Citro2D and Citro3D.
Run `make` to build `circleclick.3dsx`. Run `make test` with a native C++17
compiler to exercise the coordinate mapping and practice session.

For wireless deployment, open the Homebrew Launcher netloader with Y and
run `make deploy`. Optionally set `DS_IP=192.168.1.100` in a local `.env`
using the console's address. Without it, 3dslink uses discovery.

## Hardware playtest

1. In Tablet mode, touch each corner. The top cursor should follow within the centered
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

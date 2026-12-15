# CircleClick

Native Nintendo 3DS target practice. Aim on the lower screen while watching
the upper screen. The current build tests the controls before adding music.

## Build

Install devkitPro's 3DS toolchain with libctru, Citro2D and Citro3D.
Run `make` to build `circleclick.3dsx`. Run `make test` with a native C++17
compiler to exercise the coordinate mapping and practice session.

For wireless deployment, open the Homebrew Launcher netloader with Y and
run `make deploy`. Optionally set `DS_IP=192.168.1.100` in a local `.env`
using the console's address. Without it, 3dslink uses discovery.

## Hardware playtest

1. Touch each corner. The top cursor should follow within the centered
   playfield, 40 pixels in from either side. Lift to freeze it.
2. Aim at the mint target and press L or D-pad Right. A hit moves the
   target; a miss flashes red and leaves it in place. Holding a button
   should not repeat. Stylus presses alone never count.
3. Press START to pause. Use X or Y, then an unused button, to change
   either binding for this session. START resumes, A restarts and B exits
   from the pause menu.
4. Toggle SELECT during play to check average FPS, frame time and free
   linear memory. Check for stable 60 FPS and responsive aim on original
   hardware before moving on to the timed practice chart.

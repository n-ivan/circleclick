# Third-party notices

CircleClick uses [dr_mp3 0.7.4](https://github.com/mackron/dr_libs/blob/aec2dd20667f54acfdb66031217df6d240f56c52/dr_mp3.h)
by David Reid under MIT No Attribution. The [header](source/audio/vendor/dr_mp3.h)
includes the license.

The wireless manager's video decoder contains [FFmpeg 7.1.1](https://ffmpeg.org/)
libraries under the GNU Lesser General Public License 2.1 or later. They are
unmodified and built without GPL or nonfree parts. Each release includes the
[source archive](https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz). To change
FFmpeg and relink it, edit the [build script](wasm/build_ffmpeg.sh) and run
`make web`. The license text is in the runtime notices.

The menu font is derived from Lato Black Italic under the
[SIL Open Font License](assets/OFL.txt). This software is based in part on
the work of the Independent JPEG Group.

Both builds include CircleClick’s MIT license, these credits and the
[runtime notices](docs/runtime-notices.txt) in RomFS as NOTICES.txt.
The font license is in OFL.txt.

## CIA launch logo

The launch logo uses CircleClick artwork with screen layouts and animation
records from [yellows8’s ctr-logobuilder sample](https://github.com/yellows8/ctr-logobuilder).
The upstream project provides the sample for use with makerom and lists no
separate license for those records.

## Components covered by the MIT license below

- Circle difficulty, timing and stacking logic adapted from
  [ppy/osu](https://github.com/ppy/osu/tree/61f9a9fd673fd0cf20ad317d570569e6fcc66de8)
  Copyright (c) 2025 ppy Pty Ltd <contact@ppy.sh>.
- HOME Menu picture model in the CIA from
  [bannertool 1.2.3](https://github.com/carstene1ns/3ds-bannertool/tree/1.2.3)
  Copyright (C) 2015-2017 Steveice10
  Copyright (C) 2024-2026 carstene1ns

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Test dependencies

Host tests use [doctest 2.4.12](tests/vendor/doctest/LICENSE.txt) and
[fflate 0.8.2](https://github.com/101arrowz/fflate/blob/v0.8.2/LICENSE)
(MIT). Neither ships in the game.

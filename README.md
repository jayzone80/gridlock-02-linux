# GRIDLOCK '02 (Linux & macOS)

New York City, fall 2002. Skate through Hell’s Kitchen, take a cab through Midtown, or cross the bridge into New Jersey. There are twelve jobs to play through and a whole city to explore between them.

<p align="center">
  <a href="hells-kitchen.jpg"><img src="hells-kitchen.jpg" width="49%" alt="Skating toward a block party in Hell’s Kitchen"></a>
  <a href="midtown.jpg"><img src="midtown.jpg" width="49%" alt="Driving a yellow cab through Midtown at dusk"></a>
</p>

This is a Linux port (with macOS support preserved) of the game from Bijan Bowen’s Claude Opus 5.6 test. The entire game lives in [`gridlock.cpp`](gridlock.cpp), with a thin Linux compatibility layer in [`linux_compat.h`](linux_compat.h) replacing Apple's Cocoa/CoreGraphics/CoreText/AudioToolbox frameworks with SDL2, libepoxy, Cairo, FreeType2, and Fontconfig. It generates all streets, vehicles, people, sound effects, and music at startup.

### Additions in this fork
- **Linux support** (Wayland & X11, OpenGL 4.1 Core via SDL2 + libepoxy, Cairo + FreeType2 + Fontconfig rendering, SDL2 audio)
- **Dual-tank jetpack** (`ALT` to boost on foot, skateboard, BMX, or motorcycle — 15s burn, continuous 60s recharge, procedural rocket audio, nozzle flames/glow, HUD fuel bar, and replay support)
- **Redeployable parachute & mid-air skateboard deploy** (hold `CTRL` while airborne or riding a fast motorcycle/BMX to parasail-launch; release to retract; press `G` in mid-air to whip out your skateboard and land straight into a roll — full `W A S D` + mouse steering, powered paragliding with `ALT`, and replay support)
- **Traffic density slider** in **Options** (0% / OFF to 150%, with live street thinning and save persistence)
- **NVIDIA GLSL fix** removing dotted white seam artifacts from non-uniform `bump()` derivatives

## Run it on Linux

Install the development libraries (`sdl2`, `libepoxy`, `cairo`, `freetype2`, `fontconfig`, plus `clang` or `g++` and `pkg-config`):

- **Arch / CachyOS**: `sudo pacman -S clang pkgconf sdl2 libepoxy cairo freetype2 fontconfig`
- **Ubuntu / Debian**: `sudo apt install clang pkg-config libsdl2-dev libepoxy-dev libcairo2-dev libfreetype-dev libfontconfig1-dev`
- **Fedora**: `sudo dnf install clang pkgconf-pkg-config SDL2-devel libepoxy-devel cairo-devel freetype-devel fontconfig-devel`

Then build and run:

```sh
make
./gridlock
```

Progress is saved in `~/.local/share/GRIDLOCK 02/save.txt` (or `$XDG_DATA_HOME/GRIDLOCK 02/save.txt`). Press **F11**, **Alt+Enter**, or **Super+F** for fullscreen.

## Run it on macOS

You’ll need Apple’s Command Line Tools. If you don’t have them, run `xcode-select --install` in Terminal first.

Choose **Code → Download ZIP**, unzip the folder, then open Terminal in the folder containing `gridlock.cpp` and run

```sh
clang++ -std=c++17 -O2 gridlock.cpp -o gridlock \
  -framework Cocoa -framework OpenGL -framework CoreText \
  -framework CoreGraphics -framework AudioToolbox
./gridlock
```

The game uses macOS frameworks and needs no extra assets or libraries.

## First ride

Press **G** to grab your skateboard, **W** to push and **Space** to ollie. Land a trick or wreck a car, then hit **Z** to watch the replay.

| Key | Action |
| --- | --- |
| WASD or arrow keys | Move or steer |
| Mouse | Look around |
| F | Get in or out of a vehicle |
| G | Get on or off the skateboard |
| Space | Jump, ollie, hop or use the handbrake |
| Shift | Sprint, manual or wheelie |
| E | Talk, buy something or answer the phone |
| M | Open the city map |
| Z | Replay the last trick, stunt or crash |
| Tab | Show all controls |
| Esc | Pause |

Progress is saved in `~/Library/Application Support/GRIDLOCK 02/save.txt`.

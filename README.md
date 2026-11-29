# Almost Humans

![The Humans logo](pics/the_humans_title.png)

## Introduction 

'Almost Humans' is a reverse engineered port of the DOS CD version of "The Humans" by Imagitec Design, 1992.

The game is a mix between **platform** and **puzzle**, with some distant hints of "Lemmings": the objective varies per level, but it's usually one of the kind "reach this place", "take this object", "kill this enemy", "free this character". To reach the objective you'll need planning, trial-and-error, ability and timing.

You can read about it on [Wikipedia](https://en.wikipedia.org/wiki/The_Humans_(video_game)).

![Screenshot of the SDL3 port, winter level](pics/almost_humans_sdl3.png)

## 🤖 Disclaimer 🤖

Work on this port was started as an experiment to check the usability of a cheap open-weight LLM in my reverse-engineering workflows (See the section "[Tools](#tools)" below).

I usually don't release my experiments nor LLM written code, but given that

- This ended up quite playable
- I don't like wasting effort
- I'm having fun cleaning it up
- I plan to keep improving it

I decided to release it for everyone to use.

But I respect and understand the choice of people wishing to steer clear of code that has ties to LLM, so I want to be clear with this:

- **Reverse engineering** of the original DOS executable was **aided by an LLM**
- **Some of the code was written/reorganized/refactored by an LLM**, some by me, most was re-worked and cleaned up by me
- The architecture of the port is mine (and took some hints from codebases I worked on in the past: ScummVM, Reminiscence, RAW...)

## SDL3 port 

The only mandatory argument is the game-volume directory: the one holding
`HUMANS.000`, `HUMANS.001` and `HUMANS.002`.

You can use any language provided in the GOG's CD version: they should all be supported.

```sh
./humans-sdl3 /path/to/The\ Humans/volumes
```

```
humans-sdl3 [--audio adlib|beeper|mt32] [--mt32-roms <dir>]
            [--view classic|wide] [--aspect on|off]
            [--scale fit|integer] [--version] <volume-dir>
```

| option                 | meaning                                      |
| ---------------------- | -------------------------------------------- |
| `<volume-dir>`         | mandatory; holds `HUMANS.000/001/002`        |
| `--audio <driver>`     | `adlib` (default), `beeper` or `mt32`        |
| `--mt32-roms <dir>`    | ROM images for `--audio mt32`                |
| `--view classic\|wide` | level framing: `classic` (default) or `wide` |
| `--aspect on\|off`     | `on` (default) 4:3; `off` = square pixels    |
| `--scale fit\|integer` | `fit` (default) or whole-pixel `integer`     |
| `--version`, `-v`      | print the version and exit                   |

- `--audio mt32` needs libmt32emu and `--mt32-roms`; a build without
  libmt32emu accepts only `adlib` and `beeper`.
- `--mt32-roms` relative or absolute path to the MT32 roms.
- `--view wide` experimental mode that [doubles the level viewport](pics/almost_humans_wide_mode.png), making the level fully visible (a build configured with `-DHUMANSRE_VIEWPORT_WIDE=OFF` rejects it).
- `--aspect off` disables the CRT's 4:3 correction: a 320x200 screen is presented at square pixels (not stretched), the window opens at 960x600 (the picture's own ratio) instead of 960x720, and mode X keeps its 192-row field centred inside the standard 200-row box with black borders.
- `--scale integer` uses whole-pixel scale factors only, so every source pixel is the same size and the picture sits on whole pixels; the picture can be smaller than a free `fit` (at the default 960x720 window, classic is 3x and wide is 1x). A window too small for 1x keeps the fractional scale.

Note that the PC speaker driver was not available as a configuration option for the original game, and most tunes were not wired correctly (when forced to use it, the original game would exit to DOS at the first level, detecting a missing tune). I've nonetheless fixed it and added it as a curiosity. It will make your ears bleed.

### Keys

| Key / combination | function                   |
| ----------------- | -------------------------- |
| Function keys     | Switch the selected Human  |
| Arrow keys        | Move the selected Human    |
| Spacebar          | Switch the selected action |
| Z                 | Action key                 |
| F11 / Alt-Return  | Full-screen                |

### Building

Dependencies:

| Dependency   | Version             | Needed for       |
| ------------ | ------------------- | ---------------- |
| CMake        | 3.24 or newer       | the build itself |
| C compiler   | clang 23 or gcc 16  | the build itself |
| SDL3         | 3.4 or newer        | humans-sdl3      |
| libmt32emu   | 2.7 or newer        | MT32 driver (optional)  |
| clang-tidy   | same as clang       | include audit (not required for Release builds) |

Built and tested with clang 23.1.5 and gcc 16.2.1 (on Fedora 45), [SDL3](https://github.com/libsdl-org/SDL) 3.4.20 and [libmt32emu](https://github.com/munt/mt32emu) 2.7.2 

Build also tested with clang 23 on Windows 11/ARM64 using [MSYS2](https://www.msys2.org/) / CLANGARM64 environment.

The core compiles with `-Wconversion -Wextra -Werror` under both clang and gcc.

The game builds and plays without mt32emu, only `--audio mt32` needs it.

The usual command line build, with **clang**:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang
cmake --build build -j
./build/humans-sdl3
```

The same with **gcc**, in its own build directory:

```sh
cmake -S . -B build-gcc -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc
cmake --build build-gcc -j
./build-gcc/humans-sdl3
```

Without `-DCMAKE_C_COMPILER`, CMake picks clang when it finds it on `PATH`.

Useful options: 

- `-DHUMANSRE_VIEWPORT_WIDE=OFF` drops the doubled (wide) level viewport (reducing binary size)
- `-DHUMANSRE_UNUSED_INCLUDES=OFF` skips the clang-tidy pass (obviously not available with gcc)

#### Test suite

To run the test suite (add `-DHUMANSRE_BUILD_TESTS=ON` to the configure step, or use a `Debug` build):

```sh
ctest --test-dir build --output-on-failure -j 8
```

Some tests skip when the game data or the MT-32 ROMs are absent.

### Obtaining the resources

Obtain the PC CD version of the game (easiest and cheapest on [GOG](https://www.gog.com/en/game/the_humans_bundle) for a few €/$/whatever).

If you got the GOG version, install it and search for the `game.bin` file, which is just a dump image of the disc. Mount it and extract the volume files (`HUMANS.000/001/002`).

If you got a physical disc, just put it in a drive and extract the files.

Choose the ones from the language you're interested in: they should all be supported.

### TODO

- [Test all levels](tested_levels.md)
- Improve extended viewport mode (background graphics?)
- Controller support
- Refactor the video plane model (see core's [video.c](src/core/video.c)) to remove the static 256KiB used to model video planes and decide who owns the logic around it

## Credits

I directly took code out of these projects:

- [DOSBox staging](https://github.com/dosbox-staging/dosbox-staging): Took a good chunk of the speaker emulation from them
- [Nuked-OPL3-fast](https://github.com/tgies/Nuked-OPL3-fast): The AdLib emulation uses this library

## Tools

- [Ghidra](https://github.com/NationalSecurityAgency/ghidra): The reverse engineering suite
- [GhidrAssistMCP](https://github.com/symgraph/GhidrAssistMCP): MCP server I used to allow access to an LLM
- [DOSBox Staging](https://github.com/dosbox-staging/dosbox-staging): Self-built version with debugger to manually single-step through pieces of code
- [dosbox-automation](https://github.com/dosbox-automation/dosbox-automation/) combined with [dosbox-mcp](https://github.com/dosbox-automation/dosbox-mcp) to allow the LLM access to the live game and its memory
- [VSCodium](https://github.com/VSCodium/vscodium): My editor of choice
- [DeepSeek v4.1 Flash](https://platform.deepseek.com)
- [opencode](https://github.com/anomalyco/opencode/)

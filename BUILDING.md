# Building Open It UP: The PREX Reimplementation

You only need this if you want to modify the game or prefer to compile it yourself. To just play, see the [README](README.md).

Download this repository and open a terminal in its folder. Then run the script for your platform. On macOS and Windows, the result is saved in a folder on your **Desktop**, and the script tells you where it went.

| Version | Command | Output |
|---|---|---|
| Web | `sh run-web.sh` | `build-web/`, served on `localhost:8000` |
| macOS | `sh run-mac.sh` | `Desktop/Open It UP The PREX/` |
| Windows, from a PC | `run-windows.bat` | `Desktop\Open It UP The PREX\` |
| Windows, from macOS or Linux | `sh run-windows.sh` | `Desktop/Open It UP The PREX (Windows)/` |

Building downloads [libchdr](https://github.com/rtissera/libchdr) (BSD-3) and, on macOS and Windows, [SDL2](https://github.com/libsdl-org/SDL) (zlib) and [minimp3](https://github.com/lieff/minimp3) (CC0, to play the MP3 music), all pinned to an exact commit. The web version plays the music with the browser. The first build takes a few minutes.

Rebuilding only replaces the program, so the `Data` folder next to it is kept.

## Web

**Requirements:** [Emscripten](https://emscripten.org), CMake 3.20 or newer, Git and Python 3.10 or newer. On macOS: `brew install emscripten cmake git python`. On Windows, use WSL.

```sh
sh run-web.sh
```

The game reads its files from the browser while it runs, so it is built with Asyncify (Emscripten 3.1 or newer). The script builds the game and starts a local server. Leave it running and open <http://localhost:8000/piu.html>. Press `Ctrl+C` to stop it.

To distribute it, you need these six files from `build-web/`:

- `piu.html`, `piu.js`, `piu.wasm`
- `piu_extract.js`, `piu_extract.wasm`, `extract_worker.js`

## macOS

**Requirements:** macOS 11 or newer, Apple's command line tools (`xcode-select --install`), CMake 3.20 or newer and Git. With Homebrew: `brew install cmake git`.

```sh
sh run-mac.sh
```

The app is saved in `Desktop/Open It UP The PREX/` and opens by itself. If a copy was already open, the script closes it first. macOS may ask for permission to use the Desktop: accept it. Build details are written to `build-mac.log`.

## Windows

The Windows version of the PREX has not been tested on a Windows PC yet.

**From a Windows PC.** Requirements: Windows 10 or newer, [CMake](https://cmake.org/download/) 3.20 or newer, [Git](https://git-scm.com/download/win) and Visual Studio with the **Desktop development with C++** workload. Double-click `run-windows.bat` or run it in a terminal.

```bat
run-windows.bat
```

The game is saved in `Desktop\Open It UP The PREX\` and opens by itself. Build details are written to `build-windows.log`.

**From macOS or Linux.** Requirements: CMake, Git and mingw-w64. On macOS: `brew install cmake git mingw-w64`.

```sh
sh run-windows.sh
```

The game is saved in `Desktop/Open It UP The PREX (Windows)/`. Copy that folder to a Windows PC and open `Open It UP The PREX.exe`. Nothing else needs to be installed.

## Packaging a release

On a Mac with all the requirements above installed, run:

```sh
sh package-release.sh
```

It builds the three versions and leaves these files in `release/`, ready to upload to a GitHub release:

- `OpenItUPPREX-Windows.exe`
- `OpenItUPPREX-macOS.zip`, with the `.app`
- `OpenItUPPREX-Web.zip`, with the six web files

The script stops without packing anything if a program contains the path of the account that built it.

## Tests

The tests do not need any game files.

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

## The 60 FPS limit

The game is limited to 60 frames per second because that is how it was made, and some things depend on the frames drawn. To see what happens without the limit, uncomment `#define PIU_UNLOCK_FPS` in `src/core/frame_limiter.h`. Do it at your own risk.

## Project structure

| Folder | Contents |
|---|---|
| `src/core` | Game rules, screens and clock, independent of the platform |
| `src/render` | OpenGL drawing |
| `src/extractor` | CHD reading (the data track, in the disc's second session) and conversion of the PREX's formats (The Premiere's, plus EXTRA's charts and 3D containers) |
| `src/platform` | Web and desktop adapters |
| `assets/icons` | Game icon |
| `cmake` | Building for Windows from macOS or Linux |
| `web` | Launcher of the browser version and the extraction worker |
| `tests` | Engine tests |
| `tools` | Generates the font data of the setup screens and the icon |

## How the PREX's files are read

All of this was read from the PREX's own program (REV2, September 2001) and checked against every file of the disc. The engine is The Premiere's; the held notes, the BGA player, the demo, the charts by mode and the service menu changed, and the songs taken from EXTRA bring EXTRA's formats.

- **Data folder.** The data track keeps one copy of the game data, in `PIU` itself.
- **Resource files** (`BGA/*.DAT`): a 24-byte header, with an Adler-32 checksum of the contents and of each file inside. Textures are PNG. Their BGA is in the old format (`BGA`, 44-byte moves) or the PREX's new one (`BGA2`, 64-byte moves with a scale per axis and a blend).
- **F2 System's containers** (`BGA/901.DAT` to `922.DAT`, the songs taken from EXTRA): not encrypted, 40-byte entries; a scene (`main.vsl`), its models (`.tc`), picture lists (`.ifl`) and PNGs, identical to EXTRA's.
- **Music** (`AUDIO/*.AUD`) and **title pictures** (`TITLE/*.PNZ`): a 4-byte Adler-32, then the data with each byte bit-reversed and XORed with a 1 KB table, starting at the checksum. The table is read from the game program on the user's own disc; it is not in this repository. Inside are MP3s and 640×480 PNGs. Files are named by song: `1xx` to `5xx` the songs of the earlier games, `601`-`606` the international songs, `901`-`922` the songs taken from EXTRA; `001`-`003` the intro, selection and how-to-play music; `D103` and so on the previews.
- **Steps** (`STEP/<song>_<chart>.NOT`): the SE's format, or EXTRA's "pump 5.0" (ten tempos and held notes) for the songs taken from EXTRA and one of Advice's charts. `E1`/`E2` Easy, `H1`/`H2` Hard, `H3` Crazy for one player and `H4` for two, `DB` Double; Battle plays `E1`, `H1` and `H3` on its three stages.
- **`STAGE.CFG`**: text. `T song:bpm:title` lines, then `MODE <name>` sections of `S level song` lines, up to `MODE END`: Easy, Hard, Double, Remix, Remix Double, Crazy, Remix Crazy and `MENU`. The three Remix lists are empty and `MENU` is never shown.
- **Jackets** (`BGA/90.DAT`): `CD01`-`CD35`, four jackets each (two by two). Which jacket belongs to each song is a table of the program (37 entries), not of the files. `CD10` and `CD17` are in the table but not on the disc; no song of this disc uses them.
- **Screens.** `099.DAT` the mode and song carousels (its `02.TGA` is the countdown and `07.TGA` the levels), `99.DAT` the five mode cards (`MM_EZ`, `MM_HD`, `MM_DB`, `MM_CZ`, `MM_BTL`), `097.DAT` the animation of the chosen mode. `arrow0.sp2` (in `00.DAT`) has the held notes' bars.

The library the extractor writes: `stage.cfg`, `piu.bin`, `png/` (textures, the title pictures in `png/title/`), `spr/`, `bga/`, `f2/` (the 3D scenes), `charts/` and `mp3/`.

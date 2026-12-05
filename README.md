# Open It UP: The PREX Reimplementation

An open-source reimplementation of the **Pump It Up: The PREX** (REV2, September 2001) engine, made to play the game on modern platforms without the original arcade hardware. It follows Open It UP: 1st, 2nd, 3rd, 3rd SE, The Collection, Perfect Collection, EXTRA and The Premiere Reimplementation, and is built on The Premiere's engine, read again from the PREX's own binary.

> **In development.** The whole machine runs: attract loop and demo, title, the mode and song carousels, the game with its held notes, F2 System's 3D BGAs, results, the bonus stage and the service menu. There is very little footage of the original to compare with, so expect small differences.

> This repository contains no game files. You need your own copy to play.

> **Web version:** it only works from a web server. Double-clicking `piu.html` will not load the game. See [Web version](#web-version).

## About

Open It UP replicates the behavior of the original binary: game rules, timing, scoring, the life bar, screens, the service menu and game modes. The goal is to behave like the machine, not to reinterpret it. That is why the game runs at a fixed 60 frames per second, at any resolution you want, and why **the original's bugs are kept on purpose** (see [Original bugs kept on purpose](#original-bugs-kept-on-purpose)): they are part of how the machine played.

- **Open source.** All the code in this repository is under the [MIT](LICENSE) license. Anyone can study it, fix it or port it.
- **BYOG: bring your own game.** The engine includes no images, music, charts or code from the original game. The launcher reads a backup of your own copy and extracts the files once, on your own computer. Nothing is uploaded anywhere.
- **100% AI-assisted.** This project was made entirely with the help of artificial intelligence. We aim to make the game available and preserve it, not to produce handcrafted work. Fixes are welcome.
- **Preservation.** We support the preservation and rescue of abandonware. Arcade games depend on hardware that ages and disappears, and this is an attempt to keep this one playable.

### What the PREX brings

The PREX is The Premiere's machine with more inside than new songs:

- **111 songs:** The Premiere's songs (without the Brazilian ones), **Space Fantasy**, and **22 songs of EXTRA** (Yahwa, Circus Magic, Starian, Chicken Wing, Holiday, Monkey Magic, Final Audition Episode 1 and more), with their EXTRA charts.
- **Held notes.** EXTRA's charts bring held notes. The PREX draws and judges them with its own code, not EXTRA's (see [Held notes](#held-notes)).
- **F2 System's 3D BGAs.** The songs taken from EXTRA play the same real-time 3D scenes as on EXTRA, drawn at your screen's resolution.
- **A new BGA engine.** Every 2D BGA, old or new, goes through a rewritten player: 27 BGAs use a new format with a scale for each axis and added (glowing) layers.
- **New charts for Crazy.** With two players, Crazy plays a fourth chart (`H4`); Battle plays Easy, Hard and Crazy songs on its three stages.
- **A demo that changes.** The attract loop's demo plays Easy, Hard, Double and then Crazy steps.
- **A new service menu**, with bookkeeping, two coin slots and English, Italian and French.
- **MP3 music** on the disc, encrypted. The extractor decrypts it with the key from your own copy of the game; this program does not include it.

## Download and play

Download your version from the **Releases** section of this repository. None of them include game files.

| Version | File | Status |
|---|---|---|
| Windows | `.exe` | New, in testing |
| macOS (Apple Silicon) | `.zip` with the `.app` | New, in testing |
| Web | `.zip` (needs a web server, see [below](#web-version)) | New, in testing |

You will need these files from your own copy:

| File | Purpose | Required? |
|---|---|---|
| The PREX's CHD (any file name) | BGAs, 3D scenes, steps, sprites, jackets, title pictures, the music and the key to read it | Yes |
| `piu10.u9` | Extra sound effects (grades, coins, menus and more), the same file the O.B.G. uses | No, but those effects will be missing |

To make the CHD from a BIN/CUE backup, use `chdman` (part of MAME's tools, for example from `brew install rom-tools`):

```
chdman createcd -i game.cue -o game.chd
```

The launcher checks the disc's contents, not the file's name. It needs the PREX's disc (with `TITLE/T901.PNZ`, the first song taken from EXTRA).

**Windows.** Put the `.exe` in its own folder and open it. The program is not signed, so Windows may block it: choose **More info > Run anyway**.

**macOS.** Unzip the file, put the `.app` in its own folder and open it. It is not signed by Apple, so macOS will block it the first time: allow it in **System Settings > Privacy & Security > Open Anyway**.

To modify the game or compile it yourself, see [BUILDING.md](BUILDING.md).

### Web version

The web version **needs a web server**. If you double-click `piu.html`, the browser opens it as a local file and blocks the storage the game needs, so it will not load.

1. Unzip `OpenItUPPREX-Web.zip` into its own folder.
2. Open a terminal in that folder and start a local server ([Python](https://www.python.org/downloads/) required; on Windows, use `py` if `python3` is not found):

   ```sh
   python3 -m http.server 8000 --bind 127.0.0.1
   ```

3. Open <http://localhost:8000/piu.html> in a recent browser with WebGL 2 (Chrome, Edge, Firefox or Safari). Keep the terminal open while you play; `Ctrl+C` stops the server.

Any other web server works too. To put it online, upload the contents of the `.zip` to a static host served over **HTTPS**. Never upload the game files: each visitor picks their own copy, and it is extracted in their browser.

### Updating and saved data

Download the new version and replace the program. On Windows and macOS, keep the `Data` folder next to it so you don't have to extract again. On the web, reload the page with `Cmd+Shift+R` or `Ctrl+Shift+R`.

| Version | Extracted files | Settings, controls and the machine's settings |
|---|---|---|
| Web | That site's browsing data | That site's browsing data |
| macOS and Windows | `Data` folder, next to the game | `Data/settings.json` and `Data/eeprom.bin` |

On the web, clearing the site's data means extracting again. If macOS or Windows cannot write next to the program, they use `~/Library/Application Support/Open It UP The PREX` or `%LOCALAPPDATA%\Open It UP The PREX`. Other versions of Open It UP keep their files apart, so they can live side by side.

## How to play

1. In the launcher, choose the game's CHD (any file name) and, if you have it, `piu10.u9`. You only do this once.
2. Adjust the settings, such as the aspect ratio and screen filter (turn on [AUTO PLAY](#auto-play) if you play without a dance pad), then press **Launch game**. Launching is like turning the machine on: it starts with no credits.
3. Insert coins. By default, 5 coins are 1 credit (9 credits at most), and each player pays one credit.
4. Step on the **center** of your pad on the title screen.
5. On the mode carousel, the lower corners turn it; step on the **center twice** to choose the card in the middle, before the 30-second countdown ends.
6. On the song carousel, the lower corners turn it (hold them to keep turning). Step on the center once to mark the song in the middle (its preview plays half a second later) and again to play it. You have 60 seconds.
7. Step on each arrow as it reaches the fixed arrows at the top.

With SHOW HELP on, a how-to-play screen comes before the mode carousel. While nobody plays, the attract loop shows the logo, the title, the how-to-play screen, the logo again, the title again and a demo song. The Premiere's intro is still in the program, but the PREX never shows it.

A second player can join on either carousel by stepping on their center panel, if there is a credit (not in Double, and not while the fourth card or the fourth song of the list is in the middle; see [bugs](#original-bugs-kept-on-purpose)).

### Controls

These are the default keys.

| Panel | Player 1 | Player 2 |
|---|---|---|
| Up-left ↖ | `Q` | `U` |
| Up-right ↗ | `E` | `O` |
| Center ● | `S` | `K` |
| Down-left ↙ | `Z` | `M` |
| Down-right ↘ | `C` | `.` |

| Action | Key |
|---|---|
| Insert coin (COIN1) | `5` or `6` |
| Service menu: open and move (TEST) | `F2` |
| Service menu: select (SERVICE) | `F3` |
| CLEAR button | `F4` |
| Back to the launcher (turns the machine off) | `Esc` |
| Close the game | `Cmd+Q` on macOS, `Alt+F4` on Windows |

On some Macs the `F` keys need `Fn`. Game keys do not work in the launcher. Outside the service menu, SERVICE also counts as a coin (counted apart in BOOKKEEPING). The PREX has a second coin slot, COIN2; the port has no key for it. CLEAR empties the coins, and during a song it leaves the song.

To change them, open **Additional settings > Map controls** in the launcher. Click a panel, coin or service button, press the key you want, and press **Save** when you are done. A key cannot be used for two things. **Reset** restores the defaults, and `Esc` cancels. `Esc` cannot be assigned.

### Audio calibration

If the music feels out of step with the arrows, open **Additional settings > Calibrate audio** in the launcher. Listen to the beat, press any key on each one 20 times, and press **Save**. The arrows then wait for what you actually hear. It does not change the game's rules or timing windows. Calibrate again if you change speakers or headphones. **Set to 0** turns it off.

### Adaptive aspect ratio

**Adaptive (fills the screen)** in **Aspect ratio** stretches the game to the whole window, or the whole screen in fullscreen, whatever its shape: 16:10 like many Macs, 21:9, or a window you resized. **Original (4:3)** keeps the shape of the arcade monitor and **Widescreen (16:9)** stretches it to 16:9. Adaptive is not part of the original game.

### CRT Filter

**Screen filter** lets you play as if on an arcade monitor. **CRT Filter** works with every aspect ratio. **CRT Filter (Bezel)** is only offered with **Widescreen (16:9)**: the game keeps its 4:3 shape inside a 16:9 bezel. Both have soft scanlines on the game's 480 lines, the fine grid of a tube and a little glow around bright things. The game is still drawn at your screen's resolution, so nothing gets blurry. They only change how it looks, not the game, and they are not part of the original game.

The bezel is `Data/crt/bezel.png`, next to the game; it is written there the first time you use **CRT Filter (Bezel)**. To use another one, replace that file with a PNG of any size whose middle is see-through: the game puts the picture in the see-through window, and the frame's shadow falls on its edges. If the file cannot be read, the game goes back to the one it carries. The web version uses `bezel.png` next to `piu.html`.

### AUTO PLAY

To follow the songs without a dance pad, turn on **AUTO PLAY (every arrow PERFECT)** in **Additional settings**. The machine steps every arrow on its exact time and judges it PERFECT, and holds every held note to its end; your own steps still light the pads but do not count. It works in every mode, with one or two players.

Songs played with AUTO PLAY count like any other: the score and the grade show them, and they can earn the [bonus stage](#bonus-stage). It is saved with the other settings, so remember to turn it off when you want to play for real. It is not part of the original game and does not change the demo.

### Anti screen burn

The original draws the life bar, its low-life warning and the DEMO sign on every other frame, so they flicker 30 times a second (on a CRT they looked half bright). Shown for a long time, that flicker can leave marks on some modern screens. Turn on **Anti screen burn (no flicker)** in **Additional settings** and they stay on screen without flickering, at the brightness the flicker gives to the eye. It only changes how they look, not the game, and it is not part of the original game.

### Life and grades

PERFECT and GREAT raise the life bar and keep the combo; GOOD breaks the combo; BAD and MISS break it and take life, a MISS much more. The life bar beats with the song. STAGE BREAK sets from which stage the life bar can run out mid-song and end the game; with the default setting it cannot happen on stage 1.

Each song ends with a rating from your PERFECT, GREAT, GOOD, BAD and MISS, plus your best combo (how it is counted is [below](#bonus-stage)). **DANCE GRADE** shows your grade over your totals, and the announcer says the better grade of the two players.

| Grade | Rating |
|---|---|
| The best | 1.0 or more, with no MISS |
| Second | 0.9 or more |
| Third | 0.8 or more |
| Fourth | 0.7 or more |
| Fifth | 0.6 or more |
| Failed | below 0.6: the game ends |

## Held notes

A held note starts with an arrow and goes on as a glowing bar to its end, where another arrow closes it.

- **The start** is judged like any arrow when you step on it.
- **Keep the panel held.** Every row of the bar and its end are a PERFECT while the panel is held when they reach the top, and a MISS if it is not. They count toward the combo and the rating like any arrow.
- **While you hold it**, the bar stops at the fixed arrows and is eaten from there, the arrow at the top turns fast and its flash keeps playing. When the end reaches the top, the note is gone.
- **Letting go** is not the end: step again and hold, and the rest of the bar counts.
- Held notes only appear in charts of the songs taken from EXTRA and in one of Advice's charts.

## Game modes

| Card | Mode | Players | Stages |
|---|---|---|---|
| 1st | Easy | 1 or 2 | 3, and a bonus stage |
| 2nd | Hard | 1 or 2 | 3, and a bonus stage |
| 3rd | Double (1 player) or Battle (2 players) | 1 / 2 | Double 3 and a bonus stage; Battle 3 |
| 4th | Crazy | 1 or 2 | 3, and a bonus stage |

- **Choosing a mode.** The carousel opens on Easy and turns both ways. Step on the center to mark the card in the middle, and again to choose it. When the 30 seconds run out, the card in the middle is chosen (Easy if nothing was stepped).
- **Choosing a song.** Each mode has its own list (Easy 81 songs, Hard 90, Double 94, Crazy 44); Battle takes a different one on each stage. The carousel goes round both ways. When the 60 seconds run out, the song in the middle is played.
- **Double.** One player uses both pads, with 10 panels.
- **Battle.** Both players dance three stages, with no results between them: Easy's songs and steps on the first, Hard's on the second and Crazy's on the third (The Premiere played Hard's songs and steps on all three).
- **Crazy.** The hardest steps of 44 songs. With two players, the PREX plays a chart of its own for two (`H4`) where the songs have one (The Premiere played the one-player Crazy steps).

### Bonus stage

Nothing is kept between games: everything depends on how you play during the same credit. With two players, the better rating counts.

- **Easy, Hard and Crazy.** A rating of 0.9 or more on the three stages.
- **Double.** 1.0 or more on stage 1 (practically perfect), and 0.9 or more on stages 2 and 3.

The rating is your PERFECT count plus 0.9 of each GREAT, 0.6 of each GOOD, minus 0.5 of each BAD and 1 of each MISS, plus 0.03 of your best combo, all divided by the number of rows.

### Loading pictures

Before stage 2 the game shows `LOAD4` while it loads, and `LOAD2` and `LOAD3` before stage 3 and the bonus stage. (The Premiere showed `LOAD1` before stage 2 until the 27th of December 2000, the day of the Pump It Up Family Festival; the PREX no longer reads the date, so there is no date option.) The original keeps each picture on screen while it reads the next list from the CD. Loading here takes no time, so the port holds these pictures for 4 seconds, an estimate of that loading.

### Event mode

Turn it on from the service menu: GAME OPTION, set GAME MODE to EVENT, then SAVE AND EXIT.

- Credits are not needed.
- Each game is **one song**, chosen as usual. With two players the third card is Battle. After the grade, it goes back to the start.
- Nobody fails a song. The score is a grade from 0 to 500, out of every arrow of the song.
- With two players, both get player 1's steps.

### Free play

In COIN OPTION, set COIN1 SETTING to **FREE PLAY**, then SAVE AND EXIT. Nobody needs a credit, and coins are not counted.

## Service menu

Press `F2` at any time to open it. The PREX has a menu of its own, **SETUP MENU**:

| Page | What it does |
|---|---|
| I/O TEST | Each button ON or OFF (TEST, SERVICE, CLEAR, COIN1, COIN2) and both pads. |
| EEPROM TEST, SCREEN TEST, SOUND TEST | As in The Premiere. |
| GAME OPTION | The options below. |
| COIN OPTION | COIN1 SETTING and COIN2 SETTING. |
| BOOKKEEPING | How many COIN1 coins, COIN2 coins and SERVICE credits went in, and RESET (it asks first). |

| Option | Values | Default |
|---|---|---|
| GAME MODE | Normal, Event | Normal |
| LEVEL | 1. Easy, 2. Normal, 3. Hard | 2. Normal |
| STAGE BREAK | Off, 1 to 4 Stage | 2 Stage |
| LANGUAGE | English, Italian, French (only the menu shows it; nothing in the game changes) | English |
| DEMO SOUND | Off, On (music in the attract loop) | Off |
| SHOW HELP | Off, On (the how-to-play screen) | Off |
| COIN1 SETTING | Free play, or 1 to 10 coins per credit | 5 |
| COIN2 SETTING | 1 to 9 credits per coin | 1 |

**DEFAULT SETTING** puts that page's values back to their defaults. Use **SAVE AND EXIT** to save. The bookkeeping's counters are written when a game starts, so a coin counted and then a power-off before any game are lost. Credits are lost when the machine is turned off, as on the original. The footer shows `PUMP IT UP (REV2 / 101)` with no date. The main page shows `Lock OK` and `Err`, the count of its checks of the sound board's lock; the port has no board, so they are always OK.

The original machine also lights the cabinet lamps; that is not reproduced.

## Codes

Enter them by stepping on the panels on either carousel. The keys shown are the defaults. Each player has their own, and they do not work in Battle. The program also reads the panel that chooses the card or the song, so a code that ends on the center works when its center chooses. Entering a code again turns it off. The program remembers each player's last five panels and their last three.

The panels also play on those screens: the lower corners turn the carousel and the center marks the card in the middle. Stepping on the center twice in a row without turning the carousel in between chooses it, so if a code ends on the center and the next one does too, turn the carousel between them.

| Code | Sequence | P1 keys | P2 keys | Effect |
|---|---|---|---|---|
| Speed up | ↖ ↖ ↖ | `Q Q Q` | `U U U` | 1 → 2 → 4 → 8 → random speed → 1. |
| Speed down | ↗ ↗ ↗ | `E E E` | `O O O` | 8 → 4 → 2 → 1 → random speed, and from random speed to 4 (see [bugs](#original-bugs-kept-on-purpose)). |
| Vanish | ↖ ↖ ↗ ↗ ● | `Q Q E E S` | `U U O O K` | Arrows disappear before reaching the top. |
| Appear | ↙ ● ↘ ● ↙ | `Z S C S Z` | `M K . K M` | Arrows appear only near the top. |
| Mirror | ↖ ↙ ↗ ↘ ● | `Q Z E C S` | `U M O . K` | Each corner swaps with the opposite one. |
| Random | ↖ ↙ ↘ ↗ ● | `Q Z C E S` | `U M . O K` | Each row's arrows fall on random panels. |
| No arrows | ↖ ↗ ● ↖ ↗ | `Q E S Q E` | `U O K U O` | The arrows are not drawn, but they still count. |
| Copy | ↖ ↗ ↖ ↗ ● | `Q E Q E S` | `U O U O K` | With two players, P2 gets P1's arrows. |
| Reverse copy | ↗ ↖ ↗ ↖ ● | `E Q E Q S` | `O U O U K` | With two players, P2 gets P1's arrows mirrored. |
| Double mirror | ↙ ↖ ↗ ↘ ● | `Z Q E C S` | `M U O . K` | Double only: every arrow also appears on its mirror panel. |
| Clear all | ↙ ↘ ↙ ↘ ↙ | `Z C Z C Z` | `M . M . M` | Removes all of that player's codes. |

- **The Premiere's codes.** The PREX keeps the Premiere's table of codes as it was: five panels, and the speed up or down one step at a time.
- Every panel stepped on the carousels plays a sound, even on the pad of a player who has not joined; a code that changes something plays another.
- While an upper corner is held, the carousel lights up a mark on its side.
- **The icons.** Each player's active codes show as icons down their side of the screen, at the same places as in Perfect Collection, so on the carousels they sit over the left card and the "1P PLAYER" sign. Appear shows the icon drawn "Vanish × Random", as in Perfect Collection; Copy and Reverse copy show SYNC and COUPLE; Double mirror has no icon.

## Secrets and curiosities

All of these come from the original program; the port keeps them as they were.

- **Battle's background has a misnamed frame.** `BB.SPR`, the animated background behind Battle, lists seven frames, but the disc names the last one `BB067.TGA` instead of `BB06.TGA`. The game skips a frame it cannot find, so the background loops through six.
- **EXTRA inside.** The 3D scenes of the 22 songs taken from EXTRA are byte for byte EXTRA's, and the program carries F2 System's whole 3D library to play them. The rest of the game, held notes included, is Andamiro's own code.
- **Two BGA formats.** 27 BGAs use a new format, `BGA2`, with a scale for each axis and added layers. The old ones are converted on loading, and their header's numbers (tempo, track and start) are thrown away.
- **300 moves a layer.** The new BGA player keeps at most 300 moves for each layer. Some old BGAs have more, so their layers stop early (see [bugs](#original-bugs-kept-on-purpose)).
- **A hidden step test.** The program has a `STEP TEST MODE` screen that lists the songs and runs their charts. Nothing leads to it.
- **The title's number.** The title screen shows `101`, the program's number (The Premiere showed its version, `401`).
- **No TEST during a song.** The PREX reads the TEST button on every screen but the song, its endings and the results, so the service menu waits until the next screen. Fifty misses in a row for every player end the game only in NORMAL; in EVENT the song goes on.
- **Ten tempos.** The charts now have room for ten tempo changes, as EXTRA's do; the old charts fill four.
- **A keyboard file.** At power on, the program looks for `PIUKEY.CFG`, a list of PC keyboard keys for both pads. It is not on the disc, and the port has its own key map.
- **No more date.** The Premiere's DATE page is gone, replaced by BOOKKEEPING, and the program no longer reads the date.
- **The jackets.** The table of jackets has 37 entries: Space Fantasy goes on CD26's picture, and the songs taken from EXTRA on CD30 to CD35. It still has room for songs 923 and 924, which are not on the disc.
- **Three of each.** The codes are The Premiere's, the same table of five panels and three.

### Original bugs kept on purpose

These look like mistakes of the original program, not choices. Open It UP keeps them, because fixing them would give a different experience from the machine's.

| Bug | What happens | Why |
|---|---|---|
| Nobody joins on the fourth card | A second player cannot join while Crazy (the fourth mode card) is in the middle, nor while the fourth song of the list is. They can while Double is. | The check looks at the carousel's fourth place, where The Premiere had Double's card; the PREX moved Crazy there, and the song carousel uses the same place. |
| The help with DEMO SOUND | With DEMO SOUND on, the attract loop's how-to-play screen goes on to the mode carousel with nobody in. Nobody can choose: after 30 seconds Easy is chosen, after 60 a song plays with nobody on it, and the game ends. A player who inserts a coin there can join. | The help sends the game to the carousels when someone is in or when DEMO SOUND is on, instead of only when someone is in. |
| Up-left twice after a code | Right after a code works (or at the start of a credit), stepping ↖ ↖ is forgotten, so Vanish (↖ ↖ ↗ ↗ ●) does not work as the first code. Step on any other panel first. | The table of five-panel codes has a tenth entry, 0 0 0 ↖ ↖, that runs into the codes of three. It matches a cleared memory followed by ↖ ↖ and clears it again. |
| The demo picks songs without that chart | Many demos never start: the attract loop goes on to the next screen. | The demo takes a song from the start of the whole list, counting with another mode's number of songs (for Easy it counts Hard's, and so on), so it often lands on a song without the chart it asks for. |
| The demo sticks to Crazy | After its first three demos (Easy, Hard, Double), the machine only tries Crazy demos. | The demo turns through its kinds and stays on the last one. |
| BGA layers stop early | A few old BGAs lose a layer before the song ends (Extravaganza's backgrounds, one of Mr. Larpus's and others). | The new BGA player keeps 300 moves a layer; it then reads on into the next layer's memory. The port stops the layer at its 300th move. |
| A held note's end clears what is near | When a held note's end reaches the top held, the two rows before it in that column are cleared too. | The program clears three rows at once. |

## Disclaimer

This is a fan project with no affiliation with Andamiro or the Pump It Up rights holders. Trademarks and game content belong to their respective owners. Only use files obtained from a legal backup of your own copy.

## Thanks

The setup screens use the [Inter](https://github.com/rsms/inter) typeface, under the [SIL Open Font License](assets/fonts/OFL-Inter.txt).

To the whole Pump It Up community: to everyone who has kept the machines alive, documented the game and kept dancing for more than 25 years. This is for you. We hope you enjoy it.

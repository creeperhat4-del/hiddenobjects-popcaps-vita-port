# Hidden Objects Collection 1&2 for PS Vita (from the PC versions)

An unofficial port of 17 hidden-object games by SpinTop Games and PopCap Games to the PlayStation Vita, in one app with a
launcher. The games are the ones on the two PC discs *PopCap Hidden Object Treasure Trove*, Volume 1 and Volume 2: Mystery P.I.,
Amazing Adventures, Escape and Vacation Quest.

It uses static recompilation. Each game's x86 program is translated to C ahead of time and built for the Vita's ARM CPU. It is
not emulation. The translator, **pop86**, and the Vita side were written for these ports (the same as in the Pizza Frenzy and
Chuzzle Deluxe ports). All projects it uses are listed under [Credits](#credits).

**You don't need all 17 games.** One is enough: the collection shows what you have.

## Please read first: this port is vibecoded

Almost all of the port's code and documentation was written by an AI coding assistant. I directed the work, tested it on a
real Vita and made the decisions, but I did not write or review the code line by line.

I did it this way because I have a full-time job. I don't have the time to reverse engineer and port games by hand, and I
just want to play them on the go. If you would rather not use or support AI-assisted software, that is a fair position. Please
don't download it, and no hard feelings.

## Screenshots

| | |
|---|---|
| ![The launcher](docs/screenshots/launcher.png) | ![The Amazing Adventures page](docs/screenshots/series.png) |
| The launcher: choose a series | Then a game |
| ![Word search](docs/screenshots/word_search.png) | ![Menu over a jigsaw](docs/screenshots/menu.png) |
| Rosecliff Island: marking letters by touch, with the zoom window at the right | The menu over a jigsaw, with the selection border |

Taken in the Vita3K emulator, at the Vita's own 960x544. The games' art belongs to its owners.

## About this account

The account hosting this repository is a throwaway account, created only for these releases.

- **Please do not send direct messages to this account** in any form. They will not be read or answered.
- **If you find a problem, open an issue in the [Issues](../../issues) tab** of this repository. Include the game, your Vita
  model, firmware, plugins and what you did when it went wrong. Logs help (see [Logs](#logs)).

## No game files included

This repository does **not** contain any of the games: no executables, no code generated from them, no data files, no pictures
and no sounds. You need your own legally obtained copies.

The VPK contains the programs: the port's own code and the games' programs, translated to C and compiled for the Vita. The
LiveArea pictures, the launcher's pictures and short sounds and the trophy icons are made from the games' own art. Apart from
these it contains no pictures, sounds, music or data files of the games, and not the original executables. No game starts
without your own copy of it on the memory card.

The program never downloads anything, and neither it nor the build script tells you where to get the games. Please do not ask
for game files or links to them in the issues, and don't post any.

## The games, and which disc they are on

| Series | Game | Short name | Disc |
|---|---|---|---|
| Mystery P.I. | The Lottery Ticket | `mpi` | Volume 1 |
| | The Vegas Heist | `mpveg` | Volume 1 |
| | The New York Fortune | `mpny` | Volume 2 |
| | Lost in Los Angeles | `mpla` | Volume 2 |
| | The London Caper | `mplon` | Volume 2 |
| | Stolen in San Francisco | `mpsf` | Volume 2 |
| | The Curious Case of Counterfeit Cove | `mpine` | Volume 1 |
| Amazing Adventures | The Lost Tomb | `aa1` | Volume 1 |
| | Around the World | `aa2` | Volume 1 |
| | The Caribbean Secret | `aa3` | Volume 1 |
| | The Forgotten Dynasty | `aa4` | Volume 2 |
| | Riddle of the Two Knights | `aa5` | Volume 2 |
| Escape | Rosecliff Island | `eri` | Volume 2 |
| | Whisper Valley | `ewv` | Volumes 1 and 2 |
| | The Emerald Star | `ees` | Volume 1 |
| Vacation Quest | Australia | `vqa` | Volumes 1 and 2 |
| | The Hawaiian Islands | `vqh` | Volumes 1 and 2 |

Each disc has 10 games. Three games are on both, which makes 17. The port was made with the Volume 2 copies of those three.
Volume 1's copies work too when you build the VPK yourself.

## What you need

To play:

- A PS Vita or PS TV on HENkaku/Ensō.
- Your own copies of the games, from the two discs above.
- The data folders that `build.sh` makes from your installed games. The installed folders alone don't work on the Vita: the disc
  versions keep each game's program locked in a `.dat` file, and the script unlocks your copy for the port. See
  [Building](#building).
- About 1 GB of free space on `ux0:` for all 17 games: about 150 MB for the app and 35 to 75 MB for each game. While VitaShell
  installs the VPK it needs room for the VPK as well.
- [NoTrpDrm](https://github.com/Rinnegatamante/NoTrpDrm), only for trophies.

`libshacccg.suprx` is not needed.

To build the VPK or the data folders yourself: a Linux PC. See [Building](#building).

## Installing the games on your PC

The discs' images are `.iso` files. You don't need to unpack anything by hand:

1. Put the disc in, or open its `.iso` file: Windows 8 and later mount it with a double click. If the `.iso` is in a zip file,
   unzip it first.
2. Run the setup and install the games you want, as usual. Each goes to its own folder in
   `C:\Program Files (x86)\PopCap Games\`.
3. Do the same with the other disc, if you have both.

The build script reads these folders. You can also copy them to another PC; it only needs the folder they are in.

## Building

One command does everything: it looks for your games, unlocks their programs, makes their data folders, translates and compiles
the programs, makes the trophies and the launcher's pictures from the games' own art, and builds the VPK.

```
git clone https://github.com/creeperhat4-del/hiddenobjects-popcaps-vita-port.git
cd hiddenobjects-popcaps-vita-port
./build.sh --list "/path/to/PopCap Games"      # which games are there?
./build.sh "/path/to/PopCap Games"             # build the collection from them
```

The result is in `release/`:

| Result | What to do with it |
|---|---|
| `release/HiddenObjectsCollection.vpk` | Install it with VitaShell |
| `release/popcap/` | Copy what is in it to `ux0:data/popcap/` on the Vita |

**You need on the PC:** Linux with Python 3 (with venv), git, curl, unzip, CMake, Ninja and ffmpeg. VitaSDK is installed to
`~/vitasdk` if you don't have it. OpenJPEG and the Python packages are downloaded.

**Only some of the games?** That is normal. Games that are missing or are another version are left out and listed at the end,
with the reason. The launcher then shows only the games in your VPK, and a series without games disappears. A game that fails to
build does not stop the others.

**Adding a game later:** install it on the PC and run the same command again. Finished games are not built again; only the new
one, the launcher and the VPK are.

| Option | |
|---|---|
| `--list` | Only say which games are there, and why others are not |
| `--only "mpi aa1"` | Only these games, by their short names |
| `--data-only` | Only the data folders, to use with a finished VPK. Needs only Python 3 (and ffmpeg for the launcher's music) |

You can give more than one folder, for example one per disc: `./build.sh "/disc1/PopCap Games" "/disc2/PopCap Games"`.

- **Time and space:** each game takes several minutes to compile. The work folder needs about 1 GB for the tools and up to
  about 100 MB for each game.
- After an update of the port, all games are compiled again. The data folders and the tools are kept.
- If a step fails, the script shows the end of its log. Fix the cause and run the same command again; finished steps are not
  repeated. To build one game again from the start, delete `work/logs/program_<short name>.done`.
- The folders in `release/popcap/` are your copies of the games. Never share them.

### How the games' folders are laid out

For each game the script needs two files from its installed folder: the `.dat` file with the game's program (about 1 to 2 MB),
and the data file. That is `Resource.dll` or `Resources.dll` in the five oldest games (The Lottery Ticket, The Vegas Heist, The
New York Fortune, The Lost Tomb, Around the World), and a `.z` file in the others. [games.tsv](games.tsv) lists them.

The `.dat` file is encrypted, as part of the discs' copy protection. The program that the installer puts beside it unlocks it when
you start the game on a PC, and [tools/program.py](tools/program.py) does the same here, with your installed copy. It then checks
the result against the checksum in games.tsv. This happens only in the build script: the VPK contains nothing that unlocks
anything. In some countries the law restricts this even for a copy you own, so check the rules where you live.

The data folder it makes is the game's folder without the installer's and the copy protection's files. In seven games the data
file is also rewritten: its pictures and sounds are already compressed, and the port stores them without the second packing, so
that the Vita loads them faster. Every file is compared with the original afterwards.

### What is in this repository

- `build.sh`, `games.tsv`: the build, and the table of the 17 games.
- `pop86/pop86.py`: the translator. It reads a game's program and writes it as C (into `work/`, never into the repository).
- `pop86/win32.c`, `win_*.h`: the Windows functions the games call.
- `pop86/host_vita.c`: the Vita side: picture, buttons, touch screen, on-screen keyboard. `host_sdl.c` is the PC side, for
  tests.
- `pop86/native/`: parts rewritten as native code. All 17 games share one engine, so most files are shared (links to
  `native/mpine`, `native/eri` and `native/aa1`): the engine's drawing (`gf.c`), the sound (`snd.c`), the data files
  (`pack.c`, `packrd.c`, `resdll.c`), the controller (`hogpad.c`), the button prompts and the border (`skin.c`), the trophies
  (`hogtroph.c`) and the save checks (`hogsave.c`). Each game adds its own small files.
- `pop86/hooks/`: which parts of each game's program the native functions replace.
- `pop86/side.h`, `zoom.h`: the panel at the right with the zoom window.
- `pop86/launcher/`: the launcher.
- `tools/`: unlocking the games' programs, unpacking their data files, listing the sizes of their pictures (so that the port can
  load them in the background), the trophy packs, and the launcher's pictures and sounds.

## Installing on the Vita

1. Install `HiddenObjectsCollection.vpk` with VitaShell: your own, or the one from the [Releases](../../releases) page. With the
   one from the Releases page you still make the data folders on your PC: `./build.sh --data-only "/path/to/PopCap Games"`.
2. Copy what is in `release/popcap/` to `ux0:data/popcap/`, so that you have for example `ux0:data/popcap/mpi/MPI.exe`. The
   folder `launcher` has the menu music for the launcher; it is optional.
3. Start the collection. A game whose folder is missing shows "Not Installed".

To update, install the new VPK over the old one. Your saves and the data folders stay, and you don't have to make the data
folders again. If you build the VPK yourself, run `git pull` and the same build command again.

Optional: the launcher can play a short video of a game when you rest on it. None are included. If you want them, put your own
recording at `ux0:data/popcap/launcher/<short name>.mp4` (H.264, 368x272, 30 frames per second, AAC sound).

## Playing

### The launcher

Choose a series, then a game. The page behind the list shows a scene from the game you are on, and its own menu music plays.
When you leave a game with its EXIT button, you come back to the launcher.

| Action | Vita |
|---|---|
| Choose | D-pad, left stick or touch |
| Open the series / play the game | Cross or START |
| Back | Circle |
| Next or previous series | L / R |
| Music on or off | Triangle |
| Help | Square |

### In the games

In a hidden-object scene:

| Action | Vita |
|---|---|
| Move the pointer | Left stick |
| Move it slowly, for small objects | Right stick, or hold L |
| Pick up the object under the pointer | Cross or R |
| Hint | Triangle or SELECT |

In menus and puzzles:

| Action | Vita |
|---|---|
| Choose a button, a tile or a letter | D-pad |
| Press it | Cross |
| Choose the next jigsaw piece | D-pad, or L / R |
| Pick up a piece, put it down | Cross |
| Turn a jigsaw piece in your hand, or a tile | L = to the left, R = to the right |
| Mark a word in a word search | Hold Cross and move with the D-pad |
| Next place on the map | L / R |
| Type a name | Square (opens the Vita's keyboard) |

Everywhere: START opens the menu or pauses, Circle goes back. The panel at the right shows what the buttons do at that moment.

By touch:

- **Scenes:** tap an object. Or slide your finger over the picture: the zoom window shows what is under it. Hold still for a
  moment and let go to pick it up.
- **Puzzles:** drag a jigsaw piece to its place and let go, drag from one tile to another to swap them, and draw over the
  letters of a word.
- Tapping works everywhere: buttons, tiles and pieces.

The games are 4:3, so their picture is at the left of the screen. The rest shows a zoom window with the place around your
pointer, for the small objects, and the button prompts, both in the game's own art. The controller never marks a hidden object
for you.

### Speed

The games run at 30 frames per second, the same as the PC versions. Moving to a new scene still causes a pause, about half a
second in Around the World, and a busy moment in a puzzle can cause a short dip. The port sets the CPU to 444 MHz in
the games and 333 MHz in the launcher (444 MHz while it loads); the GPU and the memory stay at their normal speeds.

## Status

Version 1.1.0. All 17 games were run on a PC, with nearly every kind of puzzle in them. On a real Vita, a part of the games has been played so far, among them The Curious Case of Counterfeit Cove, The Vegas Heist, The Lost
Tomb, Around the World, Riddle of the Two Knights and Rosecliff Island. The changes in each version are in the
[changelog](CHANGELOG.md).

Known issues:

- Not every game has been tested on a real Vita yet. Please report how yours run.
- No game has been played from beginning to end yet, and not every ending has been seen.
- Most trophies have not been earned in a real playthrough yet. If one does not unlock when it should, please report it.
- Loading a game takes about 15 seconds, and moving to a new scene about half a second.

## Saves

Each game keeps its save in `ux0:data/popcap/<short name>/save/`. The port keeps the last three copies in `save/backup/`, and
puts the newest good one back if a save is damaged, for example by a flat battery. To move your progress to another Vita, copy
the `save` folder. To start over, delete the whole `save` folder, backups included.

## Trophies

Every game has its own trophy set with a platinum: 16 to 20 trophies each, 293 in all. The names and tasks were written for
this port, and the icons are made from the games' pictures. Trophies need the
[NoTrpDrm](https://github.com/Rinnegatamante/NoTrpDrm) plugin: install it and restart the Vita. The Vita then installs a
game's trophies the first time you start that game.

## Logs

- A game: `ux0:data/popcap/<short name>/log.txt`, a new one at every start.
- The launcher: `ux0:data/popcap/launcher/log.txt`.

Attach the log to bug reports, after removing anything personal.

## License

MIT. See [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). The license covers the port's own code. The games, their programs and
their art belong to their owners.

**Source code.** All of the port's source is here. The one part that can't be published is the C code translated from the games'
programs, because it belongs to the games' owners. Your PC makes it from your own copies during the build.

**Libraries under the LGPL.** The programs contain vitaShaRK (LGPL-3.0), SceShaccCgExt (LGPL-2.1), Pthreads-embedded (LGPL-2.1)
and mpg123 (LGPL-2.1). You can replace any of them by your own version and build again with `build.sh`: they are taken from
your VitaSDK. All license texts are in `LICENSES.txt` in the VPK and in [licenses/LICENSES.txt](licenses/LICENSES.txt).

## Credits

This port would not exist without:

- [VitaSDK](https://vitasdk.org) and its libraries;
- [vita2d](https://github.com/xerpi/libvita2d), by xerpi;
- [vitaShaRK](https://github.com/Rinnegatamante/vitaShaRK) and [NoTrpDrm](https://github.com/Rinnegatamante/NoTrpDrm), by
  Rinnegatamante;
- [SceShaccCgExt](https://github.com/bythos14/SceShaccCgExt), by bythos14;
- [SDL](https://libsdl.org), [libopenmpt](https://lib.openmpt.org), [libvorbis and libogg](https://xiph.org),
  [mpg123](https://www.mpg123.de), [libjpeg-turbo](https://libjpeg-turbo.org), [libpng](http://www.libpng.org),
  [XZ Utils](https://tukaani.org/xz), [OpenJPEG](https://www.openjpeg.org), [zlib](https://zlib.net) and
  [minimp3](https://github.com/lieff/minimp3);
- [Capstone](https://www.capstone-engine.org), the disassembler the translator uses on your PC;
- [Vita3K](https://vita3k.org), for testing.

The full list is in [NOTICE.md](NOTICE.md).

## Disclaimer

This is an unofficial fan project. The games were made by SpinTop Games and PopCap Games; the PopCap and SpinTop logos in the
app are part of the games' own art and do not mean that either company made or approved this port. PopCap is a trademark of
Electronic Arts Inc. PlayStation and PS Vita are trademarks of Sony Interactive Entertainment Inc. Windows is a trademark of
Microsoft Corporation. The project is not affiliated with, endorsed by or sponsored by any of them. It is provided as is,
without warranty. Use it at your own risk.

# Changelog

## 1.1.0

**Speed**

- Puzzles with many moving parts (match three, matching tiles): far less is drawn twice when particles, text and tiles move at the
  same time.
- The game no longer stops for every single picture of a new scene to look up its size; the pictures are read in the background.
  Reading a scene's files takes about 40 ms instead of 110 to 125 ms (Around the World, on a Vita). The rest of the pause is still
  there.

**Touch**

- The word search works: draw over the letters of a word. Before, touch did nothing there.
- Jigsaw pieces and tiles follow your finger: put it on a piece, drag, let go. No more double taps to pick up and put down.
- A slow tap on an object counts too. Before, only quick taps did.

**Buttons**

- L and R turn a jigsaw piece in your hand, or a tile, to the left and to the right. With nothing in your hand they choose the next
  jigsaw piece. On a map they go to the next place.
- In a scene, L makes the pointer slow and R picks up, like Cross. The right stick is a slow pointer.
- START opens the menu, pauses and resumes. SELECT gives a hint.
- In a puzzle, the D-pad stays on the pieces and no longer jumps to Menu, Pause or Hint.
- The D-pad moves the pointer in a straight line.
- The prompts at the right show the new buttons.

**Fixed**

- The Vegas Heist: jigsaw pieces could not be picked up.

**Building**

- `build.sh` compiles the games again after an update of the port. The data folders from 1.0.0 stay valid.

## 1.0.0 (first release)

- 17 hidden-object games in one app: seven Mystery P.I., five Amazing Adventures, three Escape and two Vacation Quest games, from
  the PC discs *PopCap Hidden Object Treasure Trove*, Volume 1 and Volume 2.
- A launcher in the style of the games: choose a series, then a game. Every game has its own background, from one of
  its scenes, and its own menu music; every series has its own start animation. Leaving a game brings you back to its page.
- The launcher shows its first page at once and loads the other pictures in the background.
- Any number of games: `build.sh` builds the collection from the games you have, and the launcher shows only those.
- Controls for the Vita's buttons and touch screen in all modes, with prompts and a selection border in each game's own art.
- A zoom window beside the 4:3 picture, for the small objects.
- Pictures drawn at the Vita's screen size on its GPU, a native sound engine, and data files that load faster. The games run
  at a consistent 30 frames per second, the same as the PC versions, with the CPU at 444 MHz.
- The Vita's keyboard for player names.
- Save backups: the last three copies are kept, and a damaged save is put back from them when the game starts.
- Trophies for every game, 293 in all, with icons from the games' own pictures (needs NoTrpDrm).

Known issues: not every game has been tested on a real Vita yet, and no game has been played from beginning to end. See "Status"
in the README.

# Changelog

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

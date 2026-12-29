# Music of a mod

`[CHOSEN, not recovered]` as a whole. The original game plays one piece at its menu (`Mod.desc`) and one while a level is loaded (its `.desc`). A mod can have more, in `Menu/Music.con` of its archives or beside them:

```
rem      where                  file, or several with commas: one of them each time     how loud, 0 to 1
Music.play menu                  sound/menu1.ogg,sound/menu2.ogg
Music.play leave                 sound/after.ogg                                         0.8
Music.play load@dalian_plant     sound/dalian.ogg
Music.play spawn                 sound/waiting.ogg
Music.play spawn.us              sound/waiting_us.ogg
Music.play spawn.us@wake_island  sound/waiting_wake.ogg
Music.none load@strike_at_karkand
```

| Where | When |
|---|---|
| `menu` | At the menu, instead of the piece of `Mod.desc` |
| `load` | While a level is loaded, instead of the one of its `.desc` |
| `leave` | From the moment when one leaves a match until the menu is there; it fades out, and the menu has its own |
| `spawn` | On our page of the spawn, while one waits to come in. It fades out as he enters his soldier, or closes the page |

- `.us` is the army as `gameLogic.getTeamName` has it, `@wake_island` the level. The line that fits best counts: both, then the level, then the army, then everybody. Of two lines for the same the later one counts.
- `Music.none` is silence, also where the game has something of its own. What is not written is as in the original game, and a mod without the file has nothing new.
- Files are those that the sounds of the game use (`.ogg`, `.wav`). One that is not there is silence with a word in the log; a line that makes no sense is left out, with its number in the log.
- How loud: the music volume of the player, times that of the line. *Options, Sound, Music of the pages* (`music.pages`: never, low, normal, high) is for `leave` and `spawn` alone.
- A mod without `Menu/Music.con` has none of it. `openbf2.music.state` in the console says what is played.

Nothing goes over the network, so it is the same on any server, and nothing is delivered with the engine. There is one piece at a time, as in the original (`Sound/SoundEngine/Music.cpp`): a second one ends the first.

## While he waits

Dead, and one of the pages is there: the battle is heard from afar then ([kits.md](kits.md), *Quiet while he chooses*). A map can have something better to listen to, in its own `Init.con`:

```
rem                           file, or several with commas     how loud    seconds until the next one, from and to
openbf2.deployAmbience.loop   sound/harbour.ogg                0.6
openbf2.deployAmbience.loop   sound/wind.ogg                   0.3
openbf2.deployAmbience.far    sound/far1.ogg,sound/far2.ogg    0.5         5 14
openbf2.deployAmbience.battle 20

rem                                  music: one after the other, and then the first again
openbf2.deployAmbience.music         sound/waiting1.ogg,sound/waiting2.ogg   0.7
rem                                  seconds: it comes, it goes, one goes into the next
openbf2.deployAmbience.musicFade     3 2 4
openbf2.deployAmbience.musicDelay    1
openbf2.deployAmbience.musicResume   1
openbf2.deployAmbience.musicOrder    list
```

| Line | What it does |
|---|---|
| `loop <files> [0 to 1]` | Goes on all the time that he waits. Up to 4 at once |
| `far <files> [0 to 1] [<from> [<to>]]` | One of them now and then, by chance, from another side and a little louder or quieter each time. Without seconds 6 to 18; with one number up to twice that. Up to 8 of them |
| `fade <comes> <goes>` | Seconds in which those two come and go, 0 to 30. 1.5 and 0.8 where nobody says it |
| `battle <0 to 100>` | How much is left beside it of what would be heard of the battle then. Where nobody says it: 0 beside `loop` and `far`, all of it under music alone |
| `music <files> [0 to 1]` | Music, up to 8 pieces. One that is alone goes on and on, into itself |
| `musicFade <comes> <goes> [<crosses>]` | Seconds in which it comes as he begins to wait, and goes as he comes in, and in which one piece goes into the next; 0 to 30 each. 3, 2 and 4 where nobody says it. With 0 for the last one the next begins at the end of the one before; two never cross for more than a third of the shorter one |
| `musicDelay <0 to 60>` | He has waited so many seconds before it comes: 0 |
| `musicResume 1` \| `0` | 1, as without the line: the next time that he falls it goes on where it was. 0: from the top, and of the next piece if there are several |
| `musicOrder list` \| `random` | One after the other, or by chance and never the same twice in a row |
| `none` | This map has none of all that |

- `OpenBF2/GameLogic.con` of the mod is the place for what all of its maps have. A map that says what is played (`loop`, `far`, `music`, `battle`) has only what it says; `none` alone is a map without any. How it is played
  (`fade`, `musicFade`, `musicDelay`, `musicResume`, `musicOrder`) stays as the mod has it until the map says it anew, so that a map needs one line for its piece.
- It comes as he waits, and goes as he is in his soldier, closes the page, or looks through the camera of a mate, where he hears what is there.
- The music is as loud as the player has the music of the game, times *Options, Sound, Music of the pages*; at *never* there is none. A map with music of its own silences the `spawn` of `Menu/Music.con`.
- A piece is a file like all others, also one in the archive of the map: `Levels/Dalian_plant/Sound/waiting.ogg`. It is decoded as it is heard: a long `.ogg` takes the room of its file and no more.
- What a page plays is of a menu, whatever its file is called (`BfSound::addMenuSound`): it is not turned down with the battle that it lies over.
- How loud: the effects of the menus of the player, and *Options, Sound, Sounds of the deployment* (`sound.deploy`, `openbf2.audio.deployVolume 0` to `100`). At 0 it is as if the map had none: the battle from afar.
- Without a line it is as it was. The engine has no sound of its own for it. A file that is not there, a line that makes no sense: `OpenBF2.log` says so with its number.
- Everything is played by the computer of the player: a dedicated server reads the lines and plays nothing, and on any server of the original game it is the same.

`Game/Music/AmbienceBook` reads the lines (`Code/Tests/ambience_book.cpp`), `MusicDeck` says which piece is heard, from where and how loud (`Code/Tests/music_deck.cpp`), `AmbienceEngine` plays.

## In the engine

`Game/Music/MusicBook` reads the lines and chooses (`Code/Tests/music_book.cpp`), `MusicEngine` plays, `Sound/BfSound/MusicPlayer` asks it before it plays what the game has.

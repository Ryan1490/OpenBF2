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
- `pageBuilder.setFeature music 0` takes all of it away. `openbf2.music.state` in the console says what is played.

Nothing goes over the network, so it is the same on any server, and nothing is delivered with the engine. There is one piece at a time, as in the original (`Sound/SoundEngine/Music.cpp`): a second one ends the first.

`Game/Music/MusicBook` reads the lines and chooses (`Code/Tests/music_book.cpp`), `MusicEngine` plays, `Sound/BfSound/MusicPlayer` asks it before it plays what the game has.

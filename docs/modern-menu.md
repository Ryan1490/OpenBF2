# The menu around a game

A main menu, a pause page, a loading page and an end of a round drawn with RmlUi in place of the Flash ones. `[CHOSEN, not
recovered]` Windows client only. The options page of [Graphics settings](graphics-settings.md) shares its look, its texts and
its way into the frame.

| Part | Where |
|---|---|
| What the pages ask of the game, without engine types | `Menu/Modern/ModernMenuGame.h` |
| The answers: profiles, maps, servers, loading, results | `Menu/Modern/ModernMenuGame.cpp` |
| What the pages show, on RmlUi's side | `Menu/Modern/ModernMenuHome.*` |
| Which page has the screen, the keyboard and the mouse | `Menu/Modern/ModernMenuBridge.cpp` |
| The pages: `home.rml`, `pause.rml`, `loading.rml`, `round.rml`, `home.rcss` and the texts | `Menu/Modern/pages` |
| The film behind the main menu | `RendDX9/MenuFilm.*` |

## Which menu

`page.menu` in the player's file is `modern` or `original`; the main menu and the options page both change it. A mod whose
own Flash menu does more than the retail one keeps it with `original`. `OPENBF2_GRAPHICS_SETTINGS=0`, a missing page or a font that cannot
be read give the original menu too.

`MainMenuLogic` and `BetweenRoundsLogic` still exist and hold the Flash movie. While ours has the screen they neither draw
nor, for the main menu, run it (`modern::replacesMenu`). Two things that only the movie's script did are done here: the
requests of the command line (`+joinServer`, `+hostServer`, `+playNow`) after the login, and the reason why a game ended.

## Pages

- **Main menu**: profiles (choose, create, delete, log in to an account), a match on this computer with or without bots, the
  server list, a server by its address. Statistics, demos, mods and a new online account are in the original menu, one click away.
- **Pause**: the menu key in a game. The game goes on behind it, out of focus. The main menu is not loaded, so nothing is
  waited for; leaving the match opens it, since the engine answers a menu's requests in a menu only.
- **Loading**: the map's own picture, name and briefing. The button to enter comes when the level is ready.
- **End of a round**: the winner and both teams.

The pages fill screens of every shape. The film is cut to the screen, never stretched. A page finds files of the game under
`game:`, the running mod and its archives included.

A password is typed into a page and handed to the engine. A saved one never reaches the pages: they only know that there is one.

## Origin

The use of `ISwiffHost`, the server browser, the settings of a hosted game and the ids of the messages come from BF2CE's menu
(`AndreasLauvhjell/OpenBF2CE`, branch `experimental/ce/feature/menu-rmlgui-rewrite`, 1a63121ec, GPL-3.0). The pages and their logic are
OpenBF2's own.

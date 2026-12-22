# The menu around a game

A main menu, a pause page, a loading page and an end of a round drawn with RmlUi in place of the Flash ones. `[CHOSEN, not
recovered]` Windows client only. The options page of [Graphics settings](graphics-settings.md) shares its look, its texts and
its way into the frame.

| Part | Where |
|---|---|
| What the pages ask of the game, without engine types | `Menu/Modern/ModernMenuGame.h` |
| The answers: profiles, maps, servers, loading, results | `Menu/Modern/ModernMenuGame.cpp` |
| What the pages show, on RmlUi's side | `Menu/Modern/ModernMenuHome.*` |
| How they look: colours by their part, corners, times | `Menu/Modern/ModernMenuStyle.*`, `pages/styles`, `Code/Tests/menu_style.cpp` |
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

- **Main menu**: profiles (choose, create, delete, log in to an account), a match on this computer with or without bots and
  its [rules](match-rules.md), the server list, a server by its address. Statistics, demos, mods and a new online account are in the original menu, one click away.
- **Pause**: the menu key in a game. The game goes on behind it, out of focus. The main menu is not loaded, so nothing is
  waited for; leaving the match opens it, since the engine answers a menu's requests in a menu only.
- **Loading**: the map's own pictures, name and briefing, the [map card](maps.md), the settings of the match, hints with the player's
  own keys, a bar that runs evenly ([level loading](loading.md)) and what is being loaded. A small box says that the mesh of the bots
  is being made, and goes when it is there. The button to enter comes when the level is ready.
- **End of a round**: the winner and both teams.

The pages fill screens of every shape. The film is cut to the screen, never stretched. A page finds files of the game under
`game:`, the running mod and its archives included.

A password is typed into a page and handed to the engine. A saved one never reaches the pages: they only know that there is one.

A load draws a few pictures a second, so the map card on the loading page takes no click until the level is there. The text and the
bar go on meanwhile.

## The pointer and the window

`BF2::handleInGameWinMessages` acquires the input devices again at every pass, as retail does, and leaves out the mouse while a menu
is up. A page over the running game (options, pause, the end of a load) counts as one: `modern::holdsPointer`. Without that the game
takes the mouse back from the page, and with it the pointer goes to the middle of the window. So does the end of the menus of retail, which
hands the mouse to the game (`BetweenRoundsLogic::deactivate`): not while a page of ours is the last thing on the screen. `WM_SETCURSOR` leaves the arrow alone for the same time, and all pages show one pointer, Windows'
own (`modern::arrow`), with the shape that the style sheet names (`cursor`). A page that opens over the game puts the pointer beside its
first entry; the page of a load that has ended leaves it where it is.

A script of keys (`BF2_INPUT_SCRIPT`) proves nothing of this: it goes past the devices, and the game takes itself for the window in front
meanwhile. It takes the real mouse and a second window.

## Styles

A style is a folder below `ModernMenu/styles` with a `style.txt`: colours by the part they play, how round corners are, how long
movements last, how one page gives way to the next, and letters. `styles/modern/style.txt` has every line and explains it. Ours are
*Modern*, *Sober*, *Field* and *Light*.

| File, in `<mod>/ModernMenu` or beside the program | Use |
|---|---|
| `styles/<name>/style.txt` | the lines of the style; what is missing is as in *Modern* |
| `styles/<name>/style.rcss` | added at the end of each style sheet: its rules have the last word |
| `styles/<name>/home.rml` and any other page or sheet | takes the place of ours while that style is chosen |
| `style.txt` | `style <bar> <name>`: the style for a player who has chosen none. Its other lines change that style |

So a mod recolours the pages with one line, brings a style of its own with a folder, and replaces a page where that is not enough.
Files are read again when they change, while the game runs.

- The sheets say `$accent`, and `$accent/40` for the same colour with that much cover; `$panel` has the cover that the player chose.
  `Style::dressed` puts the colours in as a sheet is read. RmlUi has no variables.
- Radii in `dp` are multiplied by `shape.round`. A real circle, such as the reach of a flag, has its radius in `px`.
- What lies on the picture of a map stays light in every style.
- The player chooses the style, a set of colours for eyes that take red for green or blue for yellow (`colour.palette`), and six colours of his
  own. A light panel turns light and shadow round, and the words on a button are dark or white, whichever is read (`Style::setColour`).
- `style.width`: the whole width of the screen, a panel, or a panel in a match alone, so that the effect of a setting is seen.

## Movement

One picture gives way to the next. When another page, view or tab takes the place of one, what was there is drawn once more, kept
(`RendDX9/PageFade`) and laid over the pictures that follow, quickly weaker: 0.24 s for a part of a page, 0.34 s for a page, 0.6 s from
the loading page into the match, times `motion.time` of the style. A page can also slide away or come nearer as it goes (`motion.page`, or the
player's `style.change`). That is one rectangle in each frame and, while it lasts, a texture as large as the screen. What comes
slides into its place meanwhile; the style sheets move `left`, `right`, `top` and `bottom` alone, which neither lays the page out
again nor makes its letters anew.

- `Ui::draw` shows the page as it was when much of it is about to change (`turned`). The change itself comes with the next picture.
- The clock is the performance counter; the tick count of Windows moves 64 times a second and made everything jerk. A picture that was
  long in coming, because a map was read for it, moves the rest on by 0.05 s at most: nothing is over before it was seen.
- A new match: the loading page comes first, and the match is started when it is there (`pageBegins`, `beginNow` in
  `ModernMenuGameEngine.h`). The stall at the beginning of a load falls on a page that is complete.
- The map of a card zooms to where it was sent in a few pictures; the point below the pointer stays where it is.
- *No animations* in the options (`style.still`) leaves all of this out.

A picture of a page that took more than a quarter of a second is told in the error stream, with what took the time.

## Origin

The use of `ISwiffHost`, the server browser, the settings of a hosted game and the ids of the messages come from BF2CE's menu
(`AndreasLauvhjell/OpenBF2CE`, branch `experimental/ce/feature/menu-rmlgui-rewrite`, 1a63121ec, GPL-3.0). The pages and their logic are
OpenBF2's own.

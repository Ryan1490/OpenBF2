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
be read give the original menu too. The page of the spawn and those beside it have a setting and a line of the mod of their own ([kits](kits.md)): they are there with either menu.

`MainMenuLogic` and `BetweenRoundsLogic` still exist and hold the Flash movie. While ours has the screen they neither draw
nor run it (`modern::replacesMenu`). Two things that only the movie's script did are done here: the
requests of the command line (`+joinServer`, `+hostServer`, `+playNow`) after the login, and the reason why a game ended.

## Pages

- **Main menu**: profiles (choose, create, delete, log in to an account); *Solo*, a match alone with bots; *Multiplayer*, with the server
  list, a server by its address, and a match that the local network sees. Both kinds of match have the same [rules](match-rules.md). Statistics, demos, mods and a new online account are in the original menu, one click away.
  While the engine makes shaders ahead, a bar at the lower right says how many are ready; nothing waits for it ([renderer and shaders](graphics-settings.md#renderer-and-shaders)).
- **Pause**: the menu key in a game, from every page of the match as well: it closes a menu, a line that he writes in and what he has in his hand first, and then it opens the pause at once.
  The game goes on behind it, out of focus. The main menu is not loaded, so nothing is
  waited for; leaving the match opens it, since the engine answers a menu's requests in a menu only.
  Nothing of the soldier is here: his kit, his place and the end of his life are on the page of the spawn, as in the original game.
- **Spawn**, unless the player prefers that of the mod: classes, a kit to put together, squads and the map card in place of the spawn screen of the mod
  ([kits](kits.md)). The game is seen behind it. Its key and its cross close it for who is alive; Escape
  opens the pause.
- **How long still.** Where a round has an end, a clock over the map of the pages counts down to it, red in the last minute (`clock.hurries` of `contents.con`), and the radio says what is left after `clock.told`
  seconds: 600, 300, 60, 30 and 10 as delivered. The time limit is that of the server (`sv.timeLimit`, *Create a match*).
- **Squad**, the second tab of that page: who is in it and how they are, its orders, who leads it, the squads that he can join ([squads](squads.md)).
  During the match a small list of the squad stays at the side of the screen.
- **Loading**: the map's own pictures, name and briefing, the [map card](maps.md), the settings of the match, hints with the player's
  own keys, a bar that runs evenly ([level loading](loading.md)) and what is being loaded. A small box says that the mesh of the bots
  is being made, and goes when it is there. The button to enter comes when the level is ready. The page stays over the first pictures of the match:
  they make everything that is drawn for the first time and take a tenth of a second or two each. It goes after twelve even ones in a row, and
  after three seconds in any case (`settles` in `ModernMenuBridge.cpp`).
- **End of a round**: the winner and both teams, and a button to go on: the match on this computer stands still until it is pressed
  (`endOfRound.swf` says `readyToPlay`, menu event 15). Enter, Space and Escape do the same, and by itself it happens with the player's own setting
  (`GeneralSettings.setAutoReady`) once the next round has begun.
- **Leaving**: between a match and the main menu. Taking a level down has no picture of its own for a second or more. The page fades in
  over the match first, then the match ends behind it (`leaveNow`), and the main menu fades in over the page. A match that ends by itself, by a
  server that is gone for example, has it too: `BF2Engine::shutdownGame` tells `modern::leavingGame` before anything is taken down.

The pages fill screens of every shape, from 4:3 to 32:9. They are written for a screen 1080 high and grow and shrink with it; on one below 900
the smallest letters shrink less (the end of `home.rcss`). The film is cut to the screen, never stretched. A page finds files of the game
under `game:`, the running mod and its archives included.

### Words are whole, or not there

- The name of a flag moves aside at the edge of the map, at every zoom, and stands over its flag where another name has the place below.
  With no room for either it is left out, and comes with the mouse on the flag.
- A vehicle in the band of a side, and a number of a ruler, is drawn when all of it fits. The arrows and the wheel go from vehicle to
  vehicle.
- In a sheet, a `max-width` or `min-width` in % does nothing good on something whose width follows its words (`position: absolute` without
  a `width`): RmlUi 6.3 works out the width that the words want with a containing block of 0 (`LayoutDetails`, `GetShrinkToFitWidth`),
  so the most is 0, and there is one word to a line. It has to be in `dp`.

`Code/Tests/ModernMenu/page_picture` finds what breaks this: its action `words` lists the words that are cut by an edge, wider than their
place, one to a line or over each other, then puts the mouse on everything that answers to it and lists them again. `press=Bots` clicks on what
says so. Run it on a page after its sheet has changed, in both languages and at 1024 x 768, 1366 x 768, 1920 x 1080 and 3440 x 1440:

`page_picture <pages> out.bmp 1366 768 french "" "home,wheel=0,find=toSolo,wheel=0,press=Bots,words"`

The weather of a running match can be changed on the pause page in tests alone, with `BF2_MENU_TESTS` in the environment.

A password is typed into a page and handed to the engine. A saved one never reaches the pages: they only know that there is one.

The map card works while the level loads. A load does not come back to the loop that reads the messages of Windows, so those of the mouse
and the plain keys are read with each picture of the page (`modern::readLoadingInput`), and no other one. While the mouse moves, the
page may take more of the load's time than the twelfth that it has otherwise. Its buttons make no sound meanwhile: the
sounds of the level are being read by the same thread.

## The pointer and the window

`BF2::handleInGameWinMessages` acquires the input devices again at every pass, as retail does, and leaves out the mouse while a menu
is up. A page over the running game (options, pause, the end of a load) counts as one: `modern::holdsPointer`. Without that the game
takes the mouse back from the page, and with it the pointer goes to the middle of the window. So does the end of the menus of retail, which
hands the mouse to the game (`BetweenRoundsLogic::deactivate`): not while a page of ours is the last thing on the screen. `WM_SETCURSOR` leaves the arrow alone for the same time, and all pages show one pointer, Windows'
own (`modern::arrow`), with the shape that the style sheet names (`cursor`). A page that opens over the game puts the pointer beside its
first entry; the page of a load that has ended leaves it where it is.

A script of keys (`BF2_INPUT_SCRIPT`) proves nothing of this: it goes past the devices, and the game takes itself for the window in front
meanwhile. It takes the real mouse and a second window.

## Another mod

*Change the mod* on the main menu lists what lies in `mods/`, with the title, the text and the version of its `mod.desc`, as the original menu does it under *Community*. The game closes and
comes back with the chosen one and the same profile (`requestActivateMod`). It is not offered in a match, nor where there is one mod alone. A mod without our pages has its own menu.

## The options

A choice of two or three short words shows all of them. How a key works (hold or toggle) stands below that key. "Reset" is pressed twice, and
means the tab that is open. The tabs of the picture say how busy the computer is: processor, graphics card and memory, by Windows' own counters, once a
second and only while the page is open (`Game/MachineWatch`).

`previews/<setting>=<value>.jpg` beside the pages, or `previews/<setting>.jpg`, is a small picture of what the chosen row does as it stands now. A mod
can bring its own in `ModernMenu/previews`. Those of the picture settings show one street, reckoned by a script from shapes and colours of our own: nothing of
the game nor of a mod is in them.

## A mod's own pages

A mod moves, colours, hides and adds what is on these pages with lines like those of `hudBuilder`, and switches single features off:
[pages.md](pages.md).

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
- An animation without an end moves things with `transform`, never with `top`, `left`, a width or a margin: those have the whole page laid out anew with every picture, 9 ms on the page of the
  squads, and an animation goes on in what is hidden. In lengths: a `translateY` in per cents does not move.
- **Only what has changed is worked out anew.** As it comes, RmlUi lays out the whole page when one word on it changes, and looks up the styles of everything beside and below an element that gets a class or the
  pointer: 5 to 15 ms on the page of the commander, several times a second. `External/rmlui` has it otherwise (`OpenBF2:` in the comments): an element out of the flow (`position: absolute`) with a width and a
  height of its own is laid out by itself; one in which nothing has changed is left as it is; a class or a pseudo class has only those looked up again that a selector with its name can concern. So give a panel a
  place and a size. `Ui::layoutDiffers` compares that with a page that is laid out from scratch: `check` in `Tests/ModernMenu/page_picture.cpp`, after every step.
- **What a row of a list has, the page has as often as there are rows.** A full match has some 160 soldiers and vehicles on the map, and with 37 bindings each that made 6000: 0.2 s for every page that closed,
  for RmlUi walked through all of them once for each (`External/rmlui`, `DataView.cpp`, has it otherwise now), and as many small expressions to read for every page that opened. So what a row says about itself with
  classes is one binding, `data-attr-class="one.classes"`, and the program writes the names (`ShownPerson::dress`); a page of a mod that has a `data-class-` for each works as before.
- **A page that opens has everything at once; so it gets little.** Its marks come with the pictures after it, 16 with each (`Card::begins`, `m_most`), and its sheets, 5 to 9 for a page, are merged the first time
  only. One page after another with a full map: 87 ms before, 15 now, without the game (`crowd=80,live,alive,spawn,click=5:5,squad,click=5:5` of `page_picture`).
- **Of a long list, say which row has changed**: `m_model.DirtyElement("cardPeople", 12)`, not `DirtyVariable`, which has every binding of every row worked out again, 10 ms for a full map, 20 times a second.
  And let everybody keep his row (`Card::inPlace`): who goes away leaves it to the next one who comes, else all rows behind his would change.
- **What moves on a map** is drawn by parts of a pixel, with a `transform` that `Card::stand` sets: soldiers, vehicles, circles, and the ground under them. Where they are is asked for with every picture
  (`Game::whereNow`), and only what is written about them five times a second. Such a mark is not seen until it has got its first place. Soldiers and vehicles are turned to where they look or go, as on the map of the
  game; an enemy soldier is not, for that one does not tell it either. `images/man.png` and `images/nose.png` are ours, and a mod can have its own.
- *No animations* in the options (`style.still`) leaves all of this out.

A picture of a page that took more than a quarter of a second is told in the error stream, with what took the time.

### As many pictures as the screen has

Retail holds its loop at 100 pictures a second (`game.lockFps`, `BF2Engine` constructor) until the scripts of a level say otherwise, and
afterwards as those scripts have left it. On a screen of 60, 144 or 165 Hz a map that is pulled then moves in uneven steps. While one of our pages
has the main menu, the loop waits for Windows to show a picture instead (`DwmFlush`), so each picture of the page is one of the screen, no more and no
fewer. In exclusive full screen it takes the rate of that screen. A game that runs, a load, and the original menu keep their own pace.

`OPENBF2_MENU_TRACE=1` writes how many pictures a page had in each second, the longest time between two, and what one took on average to read, to lay out and to draw; and for each picture that took more
than 20 ms, what it was made of. `BF2_FRAME_LOG=1` writes `FrameTime.log`: a line `SLOW` for a picture that took much longer than those before it,
with the part of the engine that took the time, and a line `MARK` when something begins that may cost one (`frameclock::mark`), such as the way into the soldier.

## How the match stands

On the pages of the squad, of the commander and of the arsenal there is a block in the right upper corner (`match.rml`, the block `match` for a mod): the flag and the tickets of his own side to the left, those of the other one to the right, with a
line for how many are left of the most that a side had in this match, and between them a plate for each flag in the colours of who holds it. They stand from his own bases to those of the enemy, so that the whole of it is a line that moves to one side or
the other. A base has a lock. With the pointer on a plate its name is there. The page *Deploy* has the same plates below its map, and larger tickets under them.

A plate blinks while the flag changes hands: red where the enemy takes one of his own side, as its sign does on the map of the original (`localCaptureActive`), and blue where his own side takes one. That the enemy is at a flag of nobody is not told:
the map of the original does not say it either.

A side that has a fifth or less of the most tickets has them in orange. The time that is left stands beside the tabs, and on *Deploy* above the map, where the match has a limit. `MatchBar` fills it in (`ModernMenuMatch`), from the same card as the map.

## Origin

The use of `ISwiffHost`, the server browser, the settings of a hosted game and the ids of the messages come from BF2CE's menu
(`AndreasLauvhjell/OpenBF2CE`, branch `experimental/ce/feature/menu-rmlgui-rewrite`, 1a63121ec, GPL-3.0). The pages and their logic are
OpenBF2's own.

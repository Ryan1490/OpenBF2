# Pages of a mod

**Status: [CHOSEN, not recovered].** Not in Battlefield 2 1.50.

Main menu, options, loading screen, page of the spawn, pause and end of a round are pages of OpenBF2 ([modern-menu.md](modern-menu.md)), in a mod that has
turned them on ([mod-functions.md](mod-functions.md)). The HUD in the game is still that of the mod. A mod changes the pages with lines like those it writes for `hudBuilder`:

```
pageBuilder.placeBlock      map right top 56 28 542
pageBuilder.showBlock       squad 0
pageBuilder.setBlockTexture kit.item Ingame/Respawn/frame.dds
pageBuilder.removeFromList  options.tabs maps
pageBuilder.setValue        loading.entersAfter 10
```

Without a line everything is as OpenBF2 has it. Each line changes one thing, and the rest stays. Kits, weapons, vehicles, flags, maps and texts come
from the mod's own files anyway.

## The files

`Pages/*.con` in the mod's `Menu_server.zip`, or in another archive that the mod mounts at `Menu`, read in the order of their names. `Spawn.con` is about the page `spawn` until a line says else, `Loading.con`
about `loading`; any other name is about every page. Battlefield 2 1.50 never reads this folder.

They are read by the console, so `if`, `include`, `var` and `rem` work. A line that is wrong is left out, and `OpenBF2.log` says what it should have been
(`Pages: Menu/Pages/spawn.con(4): pageBuilder.scaleBlock: "big" should be a number (factor)`; [mod-functions.md](mod-functions.md#openbf2log)). A block that a page does not have is told when that page is
drawn, with those that there are.

In the same folder a mod can put files that take the place of ours: `Pages/home.rml`, `Pages/images/order_attack.png`, `Pages/styles/<name>/style.txt`, `Pages/fonts/...`. The names are those of the folder `ModernMenu`
beside `BF2.exe`. Two kinds do not replace but add up: `Pages/texts/french.txt` has only the texts that are other ones, or a whole language of its own, and `Pages/blocks.txt` the blocks of its own pages.

## Trying it out

On the console, in the game, with the page on the screen: each line shows at once.

| Command | |
|---|---|
| `pageBuilder.help [command]` | all commands and what they want, or one of them |
| `pageBuilder.list [page]` | the blocks of a page |
| `pageBuilder.contents [part]` | what the pages list and count with, of the names with that part in them: ready for a file |
| `pageBuilder.outline 1` | every block gets a frame with its name |
| `pageBuilder.said` | all lines that count now, ready for a file |
| `pageBuilder.reload` | forgets what was typed and reads the files again |

A page on the console begins with `pageBuilder.page spawn`; without it the lines are about every page.

## Units

A screen is 1080 lines high, whatever its resolution, and as wide as its shape makes it: 1920 at 16:9, 2580 at 21.5:9, 1440 at 4:3. Colours go from 0 to 1. A
picture is named from `Menu/HUD/Texture`, as `hudBuilder` does, or with its whole path.

## Commands

### Which page, which window

| Command | What it does |
|---|---|
| `page page` | The lines below are about this page; all: about every page. A file is about the page it is named after |
| `forWindow from to` | The lines below count for windows of this shape alone, width by height: 2 0 is 21:9 and wider, 0 1.5 is 4:3 |
| `forEveryWindow` | The lines below count for every window again |

### Where a block stands

| Command | What it does |
|---|---|
| `placeBlock block across down x y [width height]` | Takes the block out of its place and puts it so far from that edge of the window. center and middle: so far from the middle. wide and tall: from edge to edge, and width and height are the distance from the other edge. Without a size, or 0: as large as what is in it |
| `moveBlock block x y` | So far to the right and down from where it is |
| `sizeBlock block width height` | Of a block, or of each thing in it; 0: as it is |
| `scaleBlock block factor` | All of it larger or smaller; letters stay sharp from 0.8 to 1.25 |
| `layerBlock block layer` | The higher one lies on top |
| `showBlock block on` | 0: it is not there |
| `lockBlock block on` | 1: players cannot move, size or hide it when they arrange the page |
| `limitBlock block least most [alpha]` | How small and how large they may make it, and how pale; 0.7, 1.3 and 0.4 without this line |

### What it looks like

| Command | What it does |
|---|---|
| `setBlockColor block red green blue alpha` | What it lies on; colours from 0 to 1, as for hudBuilder.setNodeColor |
| `setBlockTexture block file [fit]` | A picture behind it, .dds, .tga or .png of the mod. fit: fill, contain, cover or tile |
| `setBlockBorder block width red green blue alpha` | A line around it |
| `setBlockCorner block radius` | How round its corners are |
| `setBlockAlpha block alpha` | 0 to 1, with all that is in it |
| `setBlockPadding block left top right bottom` | Between its edge and what is in it |
| `setBlockGap block gap` | Between the things in it |
| `setBlockFlow block flow` | row: beside each other; rows: and on into another line; column: below each other |

### Its letters

| Command | What it does |
|---|---|
| `setBlockFont block family [weight]` | Interface, or a family of addFont. weight: normal or bold |
| `setBlockTextSize block size` | Height of its letters |
| `setBlockTextColor block red green blue alpha` | Like `setBlockColor`, for the letters |
| `setBlockTextAlign block align` | left, center or right |
| `setBlockTextCase block case` | asis, upper or lower |
| `setBlockTextSpacing block spacing` | Between letters |
| `setBlockTextEffect block effect size red green blue alpha` | none, shadow, outline or glow |

### Anything else

| Command | What it does |
|---|---|
| `setBlockStyle block properties` | Whatever a sheet of the pages can say (RCSS): "font-style: italic; margin-top: 4dp" |
| `setStyle selector properties` | The same for things without a name: "#spawnGo:hover" |

### Things of your own

| Command | What it does |
|---|---|
| `addPicture name file` | Another block, a picture; placeBlock puts it somewhere |
| `addText name text` | Another block, words of your own or a name of the mod's translations (HUD_TEXT_...) |
| `addButton name text command` | Another block: a click runs this line of the console |
| `addHudNode name node` | Another block: a group that the mod has made with hudBuilder, with its variables, pictures and buttons. As large as it is in the HUD, or as the block |

### All pages at once

| Command | What it does |
|---|---|
| `setColor role red green blue` | A colour of all pages by the part it plays: accent, panel, text, ... as in a style.txt |
| `setFont file [file2]` | The letters of all pages, .ttf or .otf of the mod, and the bold ones |
| `addFont family file [weight]` | Letters under a name of their own, for setBlockFont |
| `setCorners factor` | How round everything is: 0 square, 1 as ours |
| `setMotion factor` | How long movements last: 0 none, 1 as ours |
| `setPageChange change` | How one page gives way to the next: fade, slide, zoom or none |
| `setText key text [language]` | Other words in place of ours: the names are in ModernMenu/texts/english.txt |

### What the pages list, and how long and how many

| Command | What it does |
|---|---|
| `setList list item1 ... item9` | These and no others, in this order. Nine on a line; more with `addToList` |
| `addToList list item [before]` | One more, before another one or at the end; one that is there already moves |
| `removeFromList list item` | Without that one |
| `setValue value word` | A time, a number, an icon, a key |

All of them stand in [contents.con](../Code/BF2/Menu/Modern/pages/contents.con), which comes with the pages: the tabs and headings of the options, the keys that can be set, which vehicles have which icon, how close a map has to be
until its names are told, the facts of a weapon, the orders of the wheel and of the commander and their keys, the lines of a match and what each can be set to, how long a message stands. None of it is in the code. A line of a mod changes one
of them and leaves the rest. A name that is not there, an item that a list cannot have and a number out of its limits are told in `OpenBF2.log`, with what is meant:

```
Pages: Menu/Pages/mine.con(4): there is no list "option.tabs"; is it "options.tabs"? (pageBuilder.contents lists them)
```

`vehicles.named` tells what a vehicle is by a part of its name, for those whose files have no `vehicleHud.vehicleType`; `career.army.<army>` says as which of the four armies of the original awards one counts. The army of a side and the reach of the
weapons need no name: the card reads the scripts of the mod that a level runs, `run ../../Objects/faction_init.con 1 "ch"`, as the game does.

Some have room for names of the mod's own: a kind of vehicle (`setValue vehicle.submarine.icon ...` and `addToList vehicles submarine`), a place on a weapon (`spot.drum.up`), and a line on the page of a match with whatever the
console is told for it ([match-rules.md](match-rules.md#lines-of-a-mods-own)).

A block has parts, `kit.item`, and parts have states, `kit.item.chosen`. `hover`, `chosen` and `off` work with everything. A colour of `kit.item` leaves its
states as they are; its size, letters and corners count for them too.

`setBlockStyle` and `setStyle` take RCSS, the language of the sheets of RmlUi. `$accent`, `$panel` and the other colours of the style work there.
`setStyle` begins with the page: `#spawnGo` is found, `body #spawnGo` is not.

## What the pages can do

What is only seen goes with `showBlock`, and what is listed with `removeFromList`. What does something is a function that the mod turns on or leaves out: [mod-functions.md](mod-functions.md).

## Help

The button `?` beside the tabs of the squad and of the commander opens a sheet over the page (`Menu/Modern/ModernMenuHelp.h`): each order and each asset, a drawing that moves, what it does, how it is
given and when it ends, who sees it and how one escapes it. What he has in his hand is what it begins with. Escape, Enter, the cross and a click beside it close it; the letters of the page below do nothing meanwhile.

- It is a page of its own, `help.rml` and `help.rcss`, and is read when somebody asks for it, so the other two open as fast as before.
- **What is in it** follows the match: the orders of `wheel.orders` or `command.orders` in `contents.con`, the assets that his side has, also for one who gives no orders himself, their names and pictures from the mod, and for each the dials of the server
  with all that they can be. An asset that a mod has written has the words of its kind: `strike`, `drop`, `drone`, `jam`, `land`, `ship`. Its own `.hint` stands before them.
- **The words** are texts like all others: `help.order.<name>`, `help.command.<name>`, `help.asset.<kind>`, each with `.give`, `.ends`, `.note`, or `.seen`, `.against`, `.note`; `help.asset.drone.cone` is about one way of
  working. A part without a text is not there.
- **A drawing** is `help/<name>.rml`, and how it moves `help/<name>.rcss`; `help/<name>_<way>.rml` goes before it. `[[key]]` in it is a text of the pages, `[[]]` the name of what it is about. `Menu/Pages/help` of the mod goes
  before ours, for an order or a kind of its own as well. Without a drawing there are only the words. With movement switched off (*Options*, *Interface*) everything stands where it ends.
- Blocks: `help` and `help.hover`, on both pages; `pageBuilder.showBlock help 0` leaves the button out.

## The player's own arrangement

A player arranges the pages for himself: with the button "Arrange" on the page of the spawn, the key F8 on any page, or from the options. Every block gets a
frame, which he drags; the round corner sizes it, the bar at the bottom saves, takes back and exports. Edges come to lie on each other and on the margins
(Shift: not). Arrows move by one, with Shift by ten; Delete hides; Tab goes to the next one.

What he does comes on top of what the mod says, and can be nothing but `moveBlock`, `scaleBlock`, `setBlockAlpha` and `showBlock`: `OpenBF2Pages.con` in his
profile has these lines, and any other in it is left out. He adds nothing, runs no command, and touches nothing of the HUD. Each kind of window (4:3, 16:10,
16:9, 21:9, 32:9) has its own arrangement, and a mod with pages of its own has another file, `OpenBF2Pages.<mod>.con`. Part of a block always stays on the screen, and the button to come in, the one to go on after a round, questions and messages cannot be hidden.

A mod sets the limits, for each page and window like all its lines:

```
pageBuilder.lockBlock  squad 1
pageBuilder.limitBlock map 0.8 1.2 0.6
```

`openbf2.pages.arrange 0` in `openbf2.con` takes all of it away ([mod-functions.md](mod-functions.md)).

"Export" writes the arrangement of the page as lines for a mod (`OpenBF2Pages_spawn.con`): the quickest way to a page of one's own.

## Blocks

`blocks.txt` beside the pages has them all, with a word about each and where it is in the page. `pageBuilder.list` tells the same.

| Page | Blocks that can be placed | Others, and parts |
|---|---|---|
| every page | `message` | `clock`, `clock.hurries`, `help`, `page`, `button`, `button.hover`, `button.strong`, `button.strong.hover`, `button.off`, `map.title`, `map.kind`, `map.widen`, `map.tabs`, `map.tab`, `map.tab.chosen`, `map.across`, `map.up`, `map.line`, `map.letter`, `map.hatching`, `map.flag`, `map.name`, `map.vehicle`, `map.place`, `map.inset`, `map.tools`, `map.bands`, `map.band.first`, `map.band.second`, `map.band.free`, `map.tickets`, `map.force` |
| `spawn` | `army`, `classes`, `squad`, `question`, `chat`, `kit`, `choices`, `weight`, `map`, `places`, `go`, `show`, `shadeTop`, `shadeBottom`, `shadeLeft`, `shadeRight` | `army.flag`, `army.name`, `army.button`, `army.button.hover`, `army.arrange`, `classes.item`, `classes.item.hover`, `classes.item.chosen`, `squad.title`, `squad.item`, `squad.item.hover`, `squad.item.gone`, `squad.item.leader`, `squad.icon`, `squad.action`, `squad.commander`, `question.button`, `chat.line`, `chat.line.side`, `chat.line.enemy`, `chat.line.squad`, `chat.to`, `chat.field`, `chat.action`, `kit.item`, `kit.item.hover`, `kit.item.chosen`, `kit.item.fixed`, `kit.kind`, `kit.icon`, `kit.name`, `kit.count`, `choices.title`, `choices.item`, `choices.item.hover`, `choices.item.chosen`, `choices.item.off`, `choices.icon`, `choices.name`, `choices.why`, `choices.accessories`, `choices.accessories.kind`, `choices.accessory`, `choices.accessory.chosen`, `weight.text`, `weight.bar`, `weight.fill`, `places.title`, `places.item`, `places.item.hover`, `places.item.chosen`, `places.item.off`, `places.hint`, `go.hover`, `go.off`, `go.asked` |
| `squad` | `tabs`, `match`, `men`, `one`, `inside`, `question`, `chat`, `map`, `orders` | `tabs.item`, `tabs.item.hover`, `tabs.item.chosen`, `men.title`, `men.leader`, `men.item`, `men.item.hover`, `men.item.chosen`, `men.item.down`, `men.item.hurt`, `men.item.away`, `men.name`, `men.about`, `men.icon`, `men.bar`, `men.life`, `men.action`, `men.action.hover`, `men.row`, `one.name`, `one.button`, `one.fact`, `question.button`, `orders.item`, `orders.name`, `go` |
| `field` | `squad` | `squad.item`, `squad.item.whole`, `squad.item.down`, `squad.item.hurt`, `squad.item.away`, `squad.name`, `squad.told`, `squad.icon`, `squad.bar`, `squad.life` |
| `loading` | `map`, `about`, `work`, `foot`, `bar`, `veil`, `dusk` | `about.mode`, `about.title`, `about.teams`, `about.text`, `about.goal`, `facts`, `facts.item`, `facts.value`, `tip`, `foot.first`, `foot.step`, `foot.item`, `foot.left`, `foot.percent`, `foot.ready`, `bar.fill`, `picture` |
| `main` | `login`, `entries`, `player`, `version`, `shadow` | `login.title`, `login.profile`, `login.profile.chosen`, `entries.title`, `entries.item`, `entries.item.hover`, `entries.note`, `sheet`, `sheet.top`, `maps`, `maps.item`, `maps.item.hover`, `maps.item.chosen`, `map`, `setup`, `setup.tab`, `setup.tab.chosen`, `rules.line`, `rules.name`, `rules.advice`, `chip`, `chip.hover`, `chip.chosen`, `servers`, `servers.item`, `servers.item.hover`, `servers.item.chosen` |
| `pause` | `entries`, `shadow` | `entries.title`, `entries.item`, `entries.item.hover`, `entries.note` |
| `round` | `result`, `sides`, `ready` | `result.map`, `result.title`, `sides.item`, `sides.name`, `sides.player`, `sides.player.self`, `ready.button` |
| `leaving` | `about` | `about.title`, `bar`, `bar.fill` |
| `options` |  | `panel`, `side`, `side.title`, `side.tab`, `side.tab.hover`, `side.tab.chosen`, `side.status`, `head`, `list`, `list.heading`, `list.item`, `list.item.chosen` |

The map goes with its width: its height follows from it, about 180 lines more. On the whole screen it is as OpenBF2 has it.

## What is heard

Each press on a page has a sound, and which one is a line: `pageBuilder.setValue sounds.<what> <sound>`.

| `<what>` | When | As delivered |
|---|---|---|
| `press` | any button that has no other one below | `buttonPress` |
| `hover` | the pointer comes to something that can be pressed | `none` |
| `tab` | another page, another tab (`sounds.tabs` lists the classes) | `tabPress` |
| `on`, `off` | a switch | `checkboxCheck`, `checkboxUnCheck` |
| `slide` | a slider or a dial goes one step | `none` |
| `open`, `close` | a menu or a list unfolds; it goes away, or he puts away what he had in his hand | `menuButtonOpen` |
| `play` | he goes into the match | `playNow` |
| `accept`, `decline` | he answers a question, a request, an order | `accept`, `decline` |
| `order`, `asset` | a leader or a commander gives an order, uses an asset | `buttonPress` |
| `jamOn`, `jam`, `jamOff` | the enemy jams his map, his missiles or his camera: it begins, for as long as it lasts, it ends; as loud as `sounds.jam.volume` | sounds of the engine |

`<sound>` is a name of the mod's `Menu/MenuSounds.con` (`sound.addMenuSound`) or of its `GameSounds.con`, a file of the mod (`"Common/Menu/click.ogg"`, several with commas: another one each time, as loud as
`sounds.volume` says, 0.5), or `none`. One button alone: `pageBuilder.setValue sounds.<id or class>.button <sound>`, for example `sounds.spawnGo.button` for the button that goes into the match; the ids and the
classes are those of the `.rml` files. A sound that is not there is told in `OpenBF2.log` when it is wanted. Code: `ModernMenuSounds.cpp`, `Game::say`.

In a match the pages were silent before: the menu of the game answers what it is asked to play only while there is a menu.

## An example

[Spawn-1944.con](../Code/BF2/Menu/Modern/pages/examples/Spawn-1944.con) dresses the page of the spawn for the Second World War, in some thirty lines, with another
arrangement for 4:3.

## More than that

- `style.txt` and `styles/` in `Menu/Pages`, or in `<mod>/ModernMenu` beside the archives, are whole looks that a player can choose among: [modern-menu.md](modern-menu.md), "Styles". What `setColor`, `setFont`,
  `setCorners`, `setMotion` and `setPageChange` say is the look of the mod for a player who has chosen none.
- `Menu/Pages/styles/<name>/spawn.rml` takes the place of a whole page for that style alone. A `blocks.txt` beside the mod's pages names what is on it.

Tests: `bf2_page_book_check`, `bf2_page_layout_check`, and `bf2_page_contents_check`, which also looks whether the code asks for each name of `contents.con` and for no other; `page_picture` draws any page with the lines of a file (`PAGE_MOD_LINES`). Code: `Game/Pages`.

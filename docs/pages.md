# Pages of a mod

**Status: [CHOSEN, not recovered].** Not in Battlefield 2 1.50.

Main menu, options, loading screen, page of the spawn, pause and end of a round are pages of OpenBF2 ([modern-menu.md](modern-menu.md)). The HUD in the
game is still that of the mod. A mod changes the pages with lines like those it writes for `hudBuilder`:

```
pageBuilder.placeBlock      map right top 56 28 542
pageBuilder.showBlock       squad 0
pageBuilder.setBlockTexture kit.item Ingame/Respawn/frame.dds
pageBuilder.setFeature      mateCamera 0
```

Without a line everything is as OpenBF2 has it. Each line changes one thing, and the rest stays. Kits, weapons, vehicles, flags, maps and texts come
from the mod's own files anyway.

## The files

`Pages/*.con` in the mod's `Menu_server.zip`, read in the order of their names. `Spawn.con` is about the page `spawn` until a line says else, `Loading.con`
about `loading`; any other name is about every page. Battlefield 2 1.50 never reads this folder.

They are read by the console, so `if`, `include`, `var` and `rem` work. A line that is wrong is left out, and the error output says what it should have been
(`Pages: Menu/Pages/spawn.con: pageBuilder.scaleBlock: "big" should be a number (factor)`). A block that a page does not have is told when that page is
drawn, with those that there are.

A dedicated server reads them too, for the features. Both sides have the same mod, so both know the same.

## Trying it out

On the console, in the game, with the page on the screen: each line shows at once.

| Command | |
|---|---|
| `pageBuilder.help [command]` | all commands and what they want, or one of them |
| `pageBuilder.list [page]` | the blocks of a page |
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

### What the pages can do

| Command | What it does |
|---|---|
| `setFeature feature on` | What the pages can do, one by one; pageBuilder.help setFeature names them |


A block has parts, `kit.item`, and parts have states, `kit.item.chosen`. `hover`, `chosen` and `off` work with everything. A colour of `kit.item` leaves its
states as they are; its size, letters and corners count for them too.

`setBlockStyle` and `setStyle` take RCSS, the language of the sheets of RmlUi. `$accent`, `$panel` and the other colours of the style work there.
`setStyle` begins with the page: `#spawnGo` is found, `body #spawnGo` is not.

## What the pages can do

What is only seen goes with `showBlock`. What does something has a name of its own:

| Feature | 0: it is not there |
|---|---|
| `menuPages` | our main menu, loading screen, pause and end of a round; 0: those of the mod |
| `spawnPage` | our page of the spawn; 0: the one of the mod |
| `squadPage` | beside that page, the one of the [squad](squads.md): who is in it and how they are |
| `arsenalPage` | beside that page, the one of the [weapons](arsenal.md): what goes on them and what it changes |
| `squadList` | while he plays, his squad at the side of the screen |
| `downScreen` | who lies there sees how long a medic can still help him, and how to give up |
| `orderWheel` | a leader and a commander hold the key of the rose: our [wheel of the orders](orders.md) opens; 0: the rose of the mod |
| `radioList` | what waits for the answer of a leader or a commander is a list of ours, with two keys; 0: the lines of the game |
| `orderLine` | a leader and a commander can write an order: two letters of a squad and of a place |
| `commandPage` | the tab of [the commander](commander.md), and our page in place of the screen that the mod has for him |
| `battlePlan` | a commander draws [a plan of several steps](battle-plan.md), and the server sends each squad its part |
| `commandSky` | his map goes over into the level itself, seen from above, where the camera of the game is allowed to be |
| `damageNumbers` | over whom he hits, [how much it was](combat.md); the server has a rule of its own, `openbf2.combat.damageNumbers` |
| `healthLoss` | on the bar of his life in the HUD of the mod, [what he has just lost of it](combat.md) |
| `killerView` | who has been killed may look at the one who did it; likewise, `openbf2.combat.killerView` |
| `music` | what the mod wants to be heard at its menu and on our pages, in [Menu/Music.con](music.md) |
| `squadLead` | a leader names the next one, and members replace one who does nothing for minutes |
| `mateCamera` | [the camera on the helmet](cameras.md) of a mate: on the pages of the spawn and of the squad, and for the commander |
| `placeView` | behind that page, the place where he is going to come in; 0: what the game shows a player who waits |
| `flyIn` | from there into the soldier, when he comes in |
| `weaponView` | on that page, the thing of the kit that he has pressed stands before him in three dimensions |
| `kitChoice` | players put their kits together; 0: only what the mod unlocks, and the files of Menu/KitBuilder |
| `botKits` | bots choose among the guns of their kits |
| `accessories` | sights, silencers, ... of Menu/Accessories on the weapons, of bots too |
| `weight` | the weights of Menu/KitBuilder count |
| `arrangePages` | players arrange the pages for themselves: they move, size and hide blocks |
| `career` | [the career](career.md) of the player: ranks, weapons that open, badges and medals, and its page; 0: nothing is counted |
| `autoPictures` | photos of a level that has none are taken by the game |
| `autoMinimap` | and its minimap |

Whatever is added to the pages later gets its own name here, so that a mod can do without it: a mod about 1944 wants no camera on the helmet of a mate.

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
pageBuilder.setFeature arrangePages 0
```

"Export" writes the arrangement of the page as lines for a mod (`OpenBF2Pages_spawn.con`): the quickest way to a page of one's own.

## Blocks

`blocks.txt` beside the pages has them all, with a word about each and where it is in the page. `pageBuilder.list` tells the same.

| Page | Blocks that can be placed | Others, and parts |
|---|---|---|
| every page | `message` | `page`, `button`, `button.hover`, `button.strong`, `button.strong.hover`, `button.off`, `map.title`, `map.kind`, `map.widen`, `map.tabs`, `map.tab`, `map.tab.chosen`, `map.across`, `map.up`, `map.line`, `map.letter`, `map.hatching`, `map.flag`, `map.name`, `map.vehicle`, `map.place`, `map.inset`, `map.tools`, `map.bands`, `map.band.first`, `map.band.second`, `map.band.free`, `map.tickets`, `map.force` |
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

## An example

[Spawn-1944.con](../Code/BF2/Menu/Modern/pages/examples/Spawn-1944.con) dresses the page of the spawn for the Second World War, in some thirty lines, with another
arrangement for 4:3.

## More than that

- `style.txt` and `styles/` in `<mod>/ModernMenu` are whole looks that a player can choose among: [modern-menu.md](modern-menu.md), "Styles". What `setColor`, `setFont`,
  `setCorners`, `setMotion` and `setPageChange` say is the look of the mod for a player who has chosen none.
- `<mod>/ModernMenu/styles/<name>/spawn.rml` takes the place of a whole page. A `blocks.txt` beside the mod's pages names what is on it.

Tests: `bf2_page_book_check`, `bf2_page_layout_check`; `page_picture` draws any page with the lines of a file (`PAGE_MOD_LINES`). Code: `Game/Pages`.

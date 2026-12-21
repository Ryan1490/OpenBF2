# Graphics settings

One list of settings in the engine, presets, a file for each player and a page drawn over the game. `[CHOSEN, not
recovered]` Client only; the page needs Windows. The original options page and `Video.con` keep working as they did.

| Part | Where |
|---|---|
| The list, the presets, the player's file, what decides a value. No engine types, tested alone | `Game/GraphicsSettings.*`, `Code/Tests/graphics_settings.cmd` |
| Reads and writes the values, follows the profile and the levels | `Game/GraphicsSettingsEngine.*` |
| The page: RmlUi's side, and the engine's side with the keyboard and the mouse | `Menu/Modern/ModernMenuUi.*`, `ModernMenuBridge.*` |
| Its look and its texts, copied to `ModernMenu` beside `BF2.exe` | `Menu/Modern/pages` |
| The moment of a frame when it is drawn | `RendMisc/OverlayFrame.h` |

## Adding a setting

1. Give it a console property (`openbf2.*`), so that a mod can set it.
2. Add one line to `kSettings` in `Game/GraphicsSettings.cpp`: the values the page offers, the lightest first, a value for
   each preset or `-`, when it takes effect, what it costs.
3. Add one line to each file of `Menu/Modern/pages/texts`.

The page, the presets, the file and `openbf2.graphics.preset` follow. A property the renderer in use does not have is
left out. `graphics_settings.cmd` refuses a line that is not complete.

## What decides a value

The engine's default, then the mod's value, then the player's choice.

- The mod's value is what differs from the default after its `GameLogicInit.con`, at the start of each level. The settings
  are put back to their defaults before that script runs, so a value never leaks from one level or player to the next.
- A preset is a choice of the player: it comes before the mod.
- **Automatic**, which is also what counts while nothing was chosen, keeps the mod's value unless the preset it stands for
  is lighter. That preset comes from the graphics card's memory and family and the threads of the processor
  (`machinePreset`). Until a player chooses a preset, `Video.con` is left alone.
- **Large levels.** Automatic makes the settings marked `grows` one or two places lighter in a level with many objects or
  trees or a long view (`levelSteps`). They are counted once, when the level has been loaded.
- **Wanted frame rate.** Below it for two seconds, the settings marked `grows` get one place lighter, up to four times; ten
  seconds well above it bring one back. The view distance and the grass are never touched.
- Changing one value by hand turns the preset into Custom, and the others keep what they show.

## The player's file

`OpenBF2Graphics.txt` in the folder of the profile, and a copy in `Default` for the next start, as `Video.con` is kept.
It is replaced as a whole. A line that cannot be read costs that line; a file of another format, or one cut short, leaves
the defaults and is renamed to `.old` at the next change. One line in the client's log says so.

The levels of the original game, the resolution and the antialiasing stay in `Video.con`. The original game refuses them
while a level is loaded: what is chosen then waits as `later` in our file and is used when the next level loads, or in the
main menu for the two that reset the device. A new resolution goes back after 15 seconds without a confirmation.

`OPENBF2_GRAPHICS_SETTINGS=0` switches all of this off: engine and mod values alone count.

## The page

Opened with Pause, or with the button in the bar of the main menu. The key can be changed on the page. While it is open
the game gets neither keyboard nor mouse, and goes on. `Escape` closes it.

`settings.rml`, `menu.rcss` and the texts are plain files. They are read again when they change, and a file of the same
name in `<mod>/ModernMenu` is used in place of ours. A text that is missing in a language is taken from `english.txt`.
Without the files, or in an image without the RmlUi library, the settings work and there is no page.

`Code/Tests/ModernMenu` draws the page without the game, with a click or a key if asked, and writes a picture.

The device's state is saved and restored around the page. It allocates managed textures alone, so a reset costs nothing,
and releases them before the renderer stops.

RmlUi, its Direct3D 9 renderer and the division into files come from BF2CE (`AndreasLauvhjell/OpenBF2CE`, branch
`experimental/ce/feature/menu-rmlgui-rewrite`), whose complete menu can join this page later. The font is Roboto Condensed,
under the SIL Open Font License.

## Other players

Nothing here is sent over the network. No setting shows more than the retail game does: the view distance only goes down,
grass and smoke keep the ranges of the original levels, and soldiers cast shadows at 40 metres at most on somebody else's
server.

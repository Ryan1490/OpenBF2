# Graphics settings and the options page

One list of graphics settings in the engine, presets, a file for each player, and a page drawn over the game that also
holds the sound and the controls of the profile. `[CHOSEN, not
recovered]` Client only; the page needs Windows. The original options page and `Video.con` keep working as they did.

| Part | Where |
|---|---|
| The list, the presets, the player's file, what decides a value. No engine types, tested alone | `Game/GraphicsSettings.*`, `Code/Tests/graphics_settings.cmd` |
| Reads and writes the values, follows the profile and the levels | `Game/GraphicsSettingsEngine.*` |
| The page: RmlUi's side, and the engine's side with the keyboard and the mouse | `Menu/Modern/ModernMenuUi.*`, `ModernMenuBridge.*` |
| The sound and the controls of the profile, the capture of a key | `Menu/Modern/ModernMenuPlayer.*` |
| The navigation meshes of the bots, on the page "Game" ([navmesh.md](navmesh.md)) | `Menu/Modern/ModernMenuBots.*` |
| Its look and its texts, copied to `ModernMenu` beside `BF2.exe` | `Menu/Modern/pages` |
| The moment of a frame when it is drawn, and the picture behind it | `RendMisc/OverlayFrame.h`, `RendDX9/SoftBackground.*` |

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
- `openbf2.con` of the mod counts as well, for every level. It is run a second time when the renderer has brought its lines (`modIsRead`), so
  that the main menu shows the mod's values too.
- `openbf2.options.presets <setting> <Origin> <Low> <Medium> <High> <Ultra>` in `openbf2.con` replaces a row of the table; `-` alone takes the
  setting out of the presets. `openbf2.options.start <setting> <value>` is for a setting without a console property (`OwnValue`): what it is for a
  player who has not touched it. Both stand in `openbf2.con` alone; what cannot be used is told with what can.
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
main menu for the two that reset the device. It goes to the renderer right before ECCore 2 (`levelBegins`), the event at which
the renderer takes its levels of quality over; any later and it would change what that level has loaded already. A new
resolution goes back after 15 seconds without a confirmation.

## Screen

`screen.mode` is a window, a window without a frame that covers its monitor ("borderless"), or the full screen. It is
kept in our file and read before there is a window. `+fullscreen 0` keeps a window for that run, unless the player chose
borderless or chooses again on the page.

- A window has a title bar by which it can be moved while a page is open, and one size: that of the picture. A picture as large as the screen
  would have that bar outside of it, so the largest one that fits, with the shape of the screen where there is one, takes its place
  (`sizeForWindow`), and the one of before comes back with the other modes. In a match the hidden pointer never reaches the bar.
- Borderless is a windowed device whose back buffer is as large as the monitor. Whoever sizes the window, it keeps the
  monitor's area (`WM_WINDOWPOSCHANGING`, `Game/Main/BF2Window.cpp`), so the resolution has no effect and is not offered.
- That window has the box to minimise (`WS_MINIMIZEBOX`), so that the taskbar and Windows+D can put it away, and is never above the other
  programs: `toggleFullscreenStyle` clears `WS_EX_TOPMOST` with `SetWindowPos`, since `SetWindowLong` does not.
- Whether the game has the focus is asked of Windows at every pass (`Window::settleFocus`). The messages alone can leave a window that was
  clicked, or that was left and entered during a load, without sound and mouse. `DisableProcessWindowsGhosting` keeps Windows from putting a frozen picture in the place of the window
  while a load answers no message.
- After an exclusive full screen the desktop's size is read from Windows' settings, since the monitor still has the size of
  that full screen, and the back buffer gets it by name (`windowCoversMonitor`, `RendDX9/VideoOptions.cpp`).
- `BF2Render::setScreenMode` changes the mode in the main menu. The renderer resets the device by the path of a change of
  the resolution (`IVideoOptions::setDynamicOption(2)`), which keeps the antialiasing and tells the menus the new size. A
  mode that is not confirmed within 15 seconds goes back.
- The process works in real pixels, so a screen with enlarged text gets its full resolution in a window too.
- `screen.format` holds the list of resolutions to one shape, that of the desktop by default.

`OPENBF2_GRAPHICS_SETTINGS=0` switches all of this off: engine and mod values alone count.

## Pictures a second

`screen.frameLimit`, tab *Display*: in a match the game draws no more than that, 30 to 240 a second or as many as the screen shows (`screen`); `0`, as delivered, leaves it to `game.lockFps` of the mod. What is
shorter counts of the two. It is told at the beginning of a picture, before the keys are read, so nothing that the player does waits for it (`modern::pace`). The time that is left is not spent with going round:
a timer of Windows waits until 1.5 ms before the end (`modern::rest`), also for `game.lockFps`. Measured in DirectX 12 on Dalian Plant with 64 bots: 130 a second without, 60 and 120 with these limits.

## Renderer and shaders

`screen.renderer` is `d3d9` or `dx12`, from the next start on. The engine asks for it before there is a window, as it does for the screen mode
(`graphics::rendererAtStart`), so it is one choice for all profiles: a profile whose file has an older one does not bring it back. What draws
is `openbf2.renderer.inUse`: `d3d9`, `dx11` or `dx12`. A choice that differs from the one at the start waits. One that was there at the start
and still does not draw has fallen back, and the page names what draws instead of promising that another start will help (`rendererState`).

The option stands in the tab *Graphics*. While a choice waits there is a button below it, *Start the game again*: the game closes and comes back at the menu with the same mod and the same profile
(`BF2Engine::activateMod`, what the menu of the game does for another mod). The new process does not get the renderer that this one was started with.

Contact shadow and sun rays read the depth of the picture and need the new renderer: with Direct3D 9 their rows are grey and say so.

`openbf2.shaderCache.state` (`idle`, `listing`, `running`, `paused`, `done`, `failed`), `.done` and `.total` are read four times a second while
a page shows them (`Menu/Modern/ModernMenuShaders.cpp`): a bar at the main menu, never in a match, and a line below the options. *Shader
cache* runs `openbf2.shaderCache.rebuild` after a second click within eight seconds, at the main menu only.

Each of these rows is hidden, without an error, in an engine that lacks its property.

## Sound and controls

The two [report sliders](sound-controls.md) are local OpenBF2 console properties in
`OpenBF2Graphics.txt`. They follow the Son / Sound tab's reset and have no picture preset.
The game's voice volume also covers radio speech, its filter and nearby spoken messages.

The other sound and control values are kept in the profile's `Audio.con` and `Controls.con` by `IAudioSettings` and
`IControlSettings`; the original options page shows the same. They hold at once, and the profile is written when the page is
closed. The access to them and the list of the actions come from BF2CE's menu (below).

- A volume is heard while it is dragged. `audioKeepsDevice` (`Game/AudioSettings.cpp`) keeps `apply` from starting the sound
  device again when only volumes differ. The engine, the quality and EAX work from the next start of the game on when they
  are changed during a game, as `applyRecord` always had it.
- The page edits the copies of the control maps (`_` and the map's name), as the original page does. Every change goes to
  the maps in use with `restoreControlMaps`.
- `ControlMapManager::mapNextInput` stops the whole game until a key is pressed, ten seconds at most. The page looks at the
  input devices once per frame instead, so a game goes on. Escape leaves the key as it was and Delete empties it. A key that
  was used for another action, where the original refuses, is taken from that action, and the page says from which.
- Keys are shown as the player's keyboard calls them (`GetKeyNameText`): the game stores places on the keyboard.

## The page

Opened with Pause, or with the button in the bar of the main menu, once a profile is chosen. The key can be changed on the
page. While it is open the game gets neither keyboard nor mouse, and goes on. `Escape` closes it.

The settings are in categories: display, graphics, sound, controls, game, HUD, maps and interface. `Overlay::tabOf` says which group of the list is
where. The groups of a category stand in as many columns as the page has room for, each whole, so that the longest column is as short as can be.
*All by default* is for the category that is open.

`settings.rml`, `menu.rcss` and the texts are plain files. They are read again when they change, and a file of the same
name in `<mod>/ModernMenu` is used in place of ours. A text that is missing in a language is taken from `english.txt`.
Without the files, or in an image without the RmlUi library, the settings work and there is no page.

`Code/Tests/ModernMenu` draws the page without the game, with a click or a key if asked, and writes a picture.

The game behind the page is out of focus, pale and darker (`RendDX9/SoftBackground.*`), so that the page is easy to read. On
a screen of more than 1080 lines it is blurred two to four times: with points further apart instead, a grid shows.
For three seconds after a graphics setting was changed it is sharp again, since that is what the player wants to see.

The device's state is saved and restored around the page. RmlUi's side allocates managed textures alone, so a reset costs
nothing. The copies for the picture behind it are in the default pool: `resetDevice` releases them before every reset, and
they go as soon as the page is closed.

RmlUi, its Direct3D 9 renderer and the division into files come from BF2CE (`AndreasLauvhjell/OpenBF2CE`, branch
`experimental/ce/feature/menu-rmlgui-rewrite`), whose complete menu can join this page later. The letters are Segoe
UI, read from Windows where it is, else Roboto Condensed, which comes with the pages under the SIL Open Font License.

## Other players

Nothing here is sent over the network. No setting shows more than the retail game does: the view distance only goes down,
grass and smoke keep the ranges of the original levels, and soldiers cast shadows at 40 metres at most on somebody else's
server.

# Engine documentation

Start with [Getting started](getting-started.md), then read [Engine architecture](architecture.md)
and [Development guide](development.md). These guides cover the build, engine structure,
contribution workflow and validation requirements.

## Guides

| Topic | Guide |
| --- | --- |
| First build and runtime setup | [Getting started](getting-started.md) |
| Toolchains, targets, and build checks | [Building](building.md) |
| Engine images, source layout and lifecycle | [Engine architecture](architecture.md) |
| Recovery prerequisites, contribution rules and validation | [Development guide](development.md) |
| Function inventories and client review coverage | [Reconstruction progress](progress.md) |
| Fixes of incorrect retail behavior, and the rule for adding one | [Retail fixes](retail-fixes.md) |
| Graphics settings: the list, the presets, the player's file, and the options page with sound and controls | [Graphics settings](graphics-settings.md) |
| The main menu, pause, loading and end of a round in place of the Flash pages | [Modern menu](modern-menu.md) |
| Parachute on the jump key, hold to aim, toggles, raw mouse | [Keys and mouse](controls.md) |
| The pointer of the spawn screen and maps, moved once per frame | [HUD pointer](hud-pointer.md) |
| Texture levels, soft fences and leaves, fades between levels of detail | [Steady image](steady-image.md) |
| The shaders the engine brings, and what they share with a mod's | [Engine shaders](engine-shaders.md) |
| The sun's shadows in three maps | [Sun shadows](sun-shadows.md) |
| Shade where things touch the ground or a wall | [Contact shadows](contact-shadows.md) |
| Sunlight in the fog of a level | [Sun rays](sun-rays.md) |
| The game on Direct3D 11 and 12 | [Direct3D 11 and 12](direct3d-12.md) |
| Rain, snow, storms and wind that change during a match, the same for everybody | [Weather](weather.md) |
| Native client arithmetic, Windows library differences and numeric checks | [Native client numerics](native-client-numerics.md) |
| Deliberate differences from the original, with their reasons | [Reconstruction choices](reconstruction-choices.md) |
| Level loading: loading screen, reading ahead, `LoadTime.log` | [Level loading](loading.md) |
| Levels in the menu: map card, pictures, `map.con` in place of the `.desc` | [Levels](maps.md) |
| Work shared out over the processor's cores, soldier poses, `BF2_JOBS` | [Jobs](jobs.md) |
| Searches for the objects in view that leave out the ones with nothing to draw, `BF2_GRID_MARKS` | [Grid search](grid-search.md) |
| The simulation step of a local game spread over several frames, `game.splitStep` | [Split step](split-step.md) |
| A film of what the game draws, for tests of what moves, `OPENBF2_FILM` | [Film tap](film-tap.md) |
| Editor console commands and script undo | [Editor console guide](editor-console.md) |
| Per-frame processor and graphics card times, draws and captures during a demo | [Render measurements](render-measure.md) |
| The editor's fast lightmap trace: method, use, differences from retail | [Editor lightmaps](editor-lightmaps.md) |
| macOS port status, port rules and the client/Metal frontier | [macOS port](macos-port.md) |
| CD keys without the registry: `Registry.con` and the Windows `Registry.dat` contract | [Client registry file](registry-file.md) |

## What a mod can add

None of this is there without a line of the mod: [What OpenBF2 adds, and how a mod turns it on](mod-functions.md) lists every line and says what happens without it. The files to begin with
are in `ModKit`, with a manual in English and one in French.

| Topic | Guide |
| --- | --- |
| More for the HUD of a mod: calculations, movement, rings, sharp letters, models, cockpit displays | [More for the HUD](hud-extended.md) |
| Cameras and screens in a level or on a vehicle | [Screens and cameras](screens.md) |
| Night, warmth and both, each on a key of its own | [Visions](visions.md) |
| Damage numbers, hit sounds, the card and the view of the killer | [Combat](combat.md) |
| The view shakes by weapons, rounds and vehicles, each set for itself | [Shaking of the view](camera-shake.md) |
| A bomb stuns, a hit throws the view and the weapon, who lies there hears his heart | [Stunned and hit](stun.md) |
| Who falls sees it through his own eyes, and leaves his body when he dies | [Camera of the dead](death-camera.md) |
| Rounds that pass close press players and bots | [Suppression](suppression.md) |
| Our pages, and how a mod changes or replaces them | [Pages](pages.md) |
| The page of the commander, and assets of a mod's own | [Commander](commander.md), [Assets](command-assets.md) |
| The camera on a mate, and the satellite | [Cameras](cameras.md) |
| Squads, orders by wheel, radio or line, plans of battle | [Squads](squads.md), [Orders](orders.md), [Battle plan](battle-plan.md) |
| Kits that players put together, accessories, the arsenal | [Kits](kits.md), [Accessories](accessories.md), [Arsenal](arsenal.md) |
| Ranks, weapons that open, badges and medals; what a man has done in this round | [Career](career.md), [Records](records.md) |
| Rules of a match on one's own computer | [Match rules](match-rules.md) |
| Bots: how they think, move, take cover, speak, come back, and obey | [Bot brain](bot-brain.md), [Snipers](bot-snipers.md), [Navigation mesh](navmesh.md), [Soldiers](bot-soldiers.md), [Voices](bot-auto-voices.md), [Waves](bot-waves.md), [Commander](bot-commander.md) |
| Capture zones that a map draws | [Capture zones](capture-zones.md) |
| A radar on any vehicle | [Ability radar](ability-radar.md) |
| Sound: cover, reflections, ambient zones, the mix of a template, music, radio | [Acoustics](sound-acoustics.md), [Controls](sound-controls.md), [Music](music.md), [Closed vehicles](closed-vehicle-radio.md), [Radio gestures](radio-emotes.md) |

## macOS port

| Topic | Document |
| --- | --- |
| Directories, written files, `Registry.con` and the launch contract (the setup app relies on it) | [macOS write paths](macos-write-paths.md) |
| Cocoa host and input design, key map | [S2.4 Cocoa host and input](macos-s2-4.md) |
| Loopback harness, input scripts, scenarios and single player runs | [Scripted input and loopback harness](macos-c-input-script.md) |
| arm64 client bundle and its owner checklist | [arm64 client](macos-c-arm64-client.md) |
| Login PREFIX row and saved-profile preselection | [Profile prefix](macos-profile-prefix.md) |
| Raw vtable-slot dispatch rule and its gate | [Raw slots](macos-c-raw-slots.md) |
| Effect request grammar, prebuild and coverage | [Effect permutations](macos-c-fx-permutations.md) |
| AI behaviour and action-plan reconstruction plan | [AI behaviour plan](macos-ai-behaviour-plan.md) |
| D3D9/D3DX source inventory (generated by `tools/macos/d3d9_inventory.py`) and its review | [Inventory](macos-d3d9-inventory.md), [review](macos-r0-d3d9-inventory.md) |
| Demo recording and playback, the demo gate | [Demo](tracks/game/demo.md) |
| Game frontier closure ledger | [Frontier closure](tracks/game/frontier-closure.md) |
| Retail probe for movie-clip prototypes | [Prototype probe](tracks/game/swf-proto-retail-probe.md) |
| `RendDX9_r.dll` as evidence | [rdebug findings](tracks/rend/rdebug-findings.md) |
| Rules for the work tracks (agents) | [Work tracks](tracks/README.md) |

Bink movies on macOS and Windows x64 are documented with the decoders in
[`Code/BF2/External/ffmpeg-bink/README.md`](../Code/BF2/External/ffmpeg-bink/README.md).

## Data tables read by tools

These files are inputs or default outputs of committed tools and tests; edit them only through
those tools:

- `ai-reconstruct/ledger.csv` (read by `Code/Tests/test_ai_static_init.py` and the
  `tools/ai-reconstruct` and `tools/tracks/dbg` scripts), `ai-reconstruct/ledger-summary.md`,
  `ai-reconstruct/console-bindings.json` (`tools/ai-reconstruct/build_ledger.py`,
  `gen_console_bindings.py`).
- `tracks/rend/`: `ledger.csv`, `ledger-summary.md`, `rdebug-map.csv`, `attribution.csv`,
  `attribution.md` (`tools/tracks/rend_ledger.py`, `tools/tracks/attrib/`, `tools/tracks/pe_evidence.py`).
- `tracks/srv/ledger.csv`, `ledger-summary.md` (`tools/tracks/srv_ledger.py`);
  `tracks/dbg/aidll_r_functions.csv` (`tools/tracks/dbg/anchor_table.py`).
- `tracks/swf/`: `ledger.csv`, `ledger-summary.md`, `swiffplayer-gameswf-functions.csv`, the
  `s1-*.csv`/`s1-inputs.json`/`s2-scope.csv` tables and the `*-ledger-overrides.csv` files
  (`tools/tracks/swf_align.py`, `tools/tracks/swf_ledger.py`).
- `tracks/client/ledger.csv`, `tracks/client/ledger-summary.md` (`tools/tracks/client_ledger.py`);
  `tracks/markers.csv` and `progress.md` (`tools/tracks/progress.py`, checked by
  `tools/tracks/test_progress.py`). The progress tool reads all five ledgers and renderer attribution.

[AGENTS.md](../AGENTS.md) is the working policy. Third-party documentation stays with its
dependency under `Code/BF2/External/`. The validation commands are in the development guide,
with harnesses in `Code/Tests/` and `Code/Build/`. Compilation, a successful link and a
runtime milestone are different results; check the paths a test exercised before drawing
conclusions.

## Where to put new information

Keep slice notes out of the repository: slice and investigation reports, progress logs,
hand-off notes, agent task prompts, audit tables and run logs are working material, not
documentation. Fold anything a developer needs later into the guide it belongs to, or into the
source comment beside the code with its retail evidence; never cite a working note from code.

Keep stable explanations of how to build, navigate, and change the engine in these guides.
Keep function and class comments focused on ownership, ordering, ABI constraints, surprising
behavior, and unresolved work. Public documentation must state the contract or limitation
directly. Describe the implementation and test conditions required to remove a temporary
boundary beside its source marker. Keep guides focused on how the engine works and how to
change it safely.

# Reconstruction choices

## Whole-pixel menu glyph origins

`[CHOSEN, not recovered]` [Issue #45](https://github.com/kr4uzi/OpenBF2/issues/45).
Retail RendDX9 lays out glyphs in whole font units (`0x100A4BF0`) and scales their
quads to fractional device positions (`0x100A3DE0`). The rebuilt menu keeps that
layout, advances, measurement, caret and visible text window, but rounds each scaled
glyph origin independently to the nearest whole pixel, with half-pixel ties toward
positive infinity. This keeps atlas sampling at a consistent pixel phase without
accumulating drift along long passwords, digit strings or other unbroken text.

For finite scaled origins in the output integer range, every origin differs from its
unsnapped position by at most half a device pixel, for any run length and scale.
Adjacent spacing changes by less than one device pixel, and increasing origins remain
monotonic. Word boundaries and later glyphs have no influence: extending text leaves
earlier glyphs in place when their layout positions are unchanged. Whole-number scales
keep exact layout origins; scale 1 retains the shipped draw arithmetic. The glyph
widths are unchanged. Equal glyph steps may differ by one pixel from pair to pair:
7-unit glyphs at scale 1.25 give gaps 9 9 8 9. The earlier port's half-device-pixel
bias is retained; retail's half-font-unit bias equals it only at scale 1.
`GlyphPixelSnap.h` gives the bound's
proof; `bf2_glyph_pixel_snap_check` checks every glyph and prefix of equal- and
mixed-width runs of 30, 60 and 200 glyphs, including exact half-pixel steps.

## Uncompressed mipmaps for single-level DXT1 menu pictures

`[CHOSEN, not recovered]` The owner approved an uncompressed destination for this Windows
x64 port path. `Geom/SwiffRender.cpp`'s texture registry uses
`D3DXCreateTextureFromFileInMemoryEx` only with real D3DX on 64-bit Windows, after a
successful image-info query reports DXT1, at most one stored mip level, and width or
height greater than one. It requests A8R8G8B8, managed storage, default dimensions and
filters, and a full mip chain. All other cases retain the simple loader. In particular,
failure of the image-info query still proceeds to that loader and does not introduce a
new failure return or change the later use of image dimensions.

The trigger is Strike at Karkand's `Info/gpm_cq_16_menuMap.png`: despite its extension it
is a 1024x1024 DDS/DXT1 picture with one stored level. Generating the ten missing levels
through the x64 `d3dx9_25.dll` encoder faults at module offset `+0x1667AF`
(`movss xmm0,[r10+rcx*4]`, with `rcx` zero-extended from `0xFFFFFFFF`). Devils Perch's
picture has an identical header and loads successfully; a header match alone does not
explain the fault. The fault does not depend on the game process or on the graphics
device: a minimal program that makes the same four-argument call on this file in a fresh
process (default floating-point control state) faults at the same offset with a hardware
device and with Direct3D's null reference device, while the Devils Perch file loads there
and the 32-bit library loads both files (eleven DXT1 levels). The workaround avoids the
64-bit library's DXT1 encoding.

Retail RendDX9 calls the image-info helper at `0x101BA291`, ignores its result, then calls
the four-argument loader at `0x101BA29C..0x101BA2A0` through `0x101C4AD4`
(IAT `0x101DB4B4`). That loader generates the full chain in the source format where
supported. The deliberate difference is the uncompressed destination format: a
1024x1024 full chain occupies about 5.3 MiB rather than 0.7 MiB in DXT1, excluding
driver overhead. Filtered pixels can differ because the generated levels are no longer
recompressed to DXT1; the top level can differ slightly too, because D3DX decodes it once
instead of the graphics hardware sampling DXT1 blocks. Dimensions, ownership and the
full-chain request stay the same.
There is no protocol or file-format change. 32-bit Windows, graphics seam builds,
macOS and Linux are unaffected.

The pure selection rule lives in `Geom/SwiffTextureLoadPolicy.h` and is checked without
Direct3D by `bf2_swiff_texture_load_policy_check`, registered with CTest and the Windows
`bf2_run_checks` target; it passes on Windows x86 and x64. Validated on Windows x64 with
the real D3DX: without this choice the client ends at `d3dx9_25.dll+0x1667AF` while
loading Strike at Karkand (16 players); with it the level loads, the client joins and a
soldier spawns. The x86 import table is unchanged.

Still exposed, because the cause inside the library is unknown and none of these has been
observed to fault:

- single-level DXT3 and DXT5 pictures through the same loader;
- DXT1 pictures that store more than one level but not the full chain: their missing levels
  are still generated through the retail call;
- texture atlas regeneration from loose source pictures and other renderer loads through
  `D3DXCreateTextureFromFileExA` with a full mip chain; normal play loads cached atlases.

Tracked in [issue 88](https://github.com/kr4uzi/OpenBF2/issues/88).

## Native light perspective arithmetic

Windows keeps the original library call (the seam build, `BF2_GFX_SEAM=ON`, replays it as the other subset platforms do); the accepted measurement and decision are recorded under [Windows light perspective library](native-client-numerics.md#windows-light-perspective-library).

## Stereo sources stay out of the EAX room in the bundled OpenAL Soft

`[CHOSEN, not recovered]` [Issue 82](https://github.com/kr4uzi/OpenBF2/issues/82). This is a
property of the replaced library, not a departure from the game's calls: BF2.exe and
BF2Audio.dll make exactly the retail calls, and the change restores, inside the library that
replaces retail's, what the original library did.

Retail plays through Creative's OpenAL, shipped as `BF2OpenAL.dll`. That library never sends a
source whose buffer format is anything other than 16-bit mono to the EAX environment:

- its software mixer marks such a source (`0x1001B110` sets the flag at source `+0x504` for
  every format other than 16-bit mono), and the per-source gain routine `0x100464D0` then sets
  that source's Room and RoomHF to -10000 mB before it computes the reverb send;
- its hardware path (`0x1001B110`) plays such a source as a 2D DirectSound buffer, without 3D
  control, and on EAX 4/5 drivers sets its active FX slots to none.

The native clients ship OpenAL Soft 1.25.2 with
`ALSOFT_EAX=ON` instead ([OpenAL Soft in every client](ci-releases.md#openal-soft-in-every-client)).
In legacy EAX mode OpenAL Soft sends every source, stereo included, to FX slot 0. The menu
music is a stereo stream on a plain source (BF2Audio `0x1000FB20`), and the in-game menu starts
it while the game runs (`0x4033B0` calls the music player's state change `0x7E1B70`) with the
listener's EAX room still set from the player's position (`0x7DEE40`, `0x100154E0`,
`0x100114E0`). Indoors the music therefore picked up the room's reverb, which retail never did.

`Code/Build/openal-soft-patches/0001-eax-no-sends-for-multichannel-sources.patch` gives OpenAL
Soft the rule for every sound the game plays: once the context's EAX state is in use, a voice
that is not mono keeps no auxiliary send. The game only creates 16-bit mono and 16-bit stereo
buffers (`OpenALSample.cpp`, `SoundFile.cpp`; the music streams 16-bit stereo), so "not mono"
and retail's "not 16-bit mono" select the same sounds; they would differ only for 8-bit or
float mono, which the patch leaves in the EAX room. The direct path is unchanged, as in
Creative's library. Unaffected: mono sources and programs that never make an EAX call.
Windows, macOS and Linux client packages all apply this patch and enable EAX using the same
build script. macOS uses the CoreAudio backend instead of Apple's EAX-less OpenAL framework;
Linux enables EAX explicitly rather than relying on upstream's non-Windows default (OFF).
This is an owner-requested native-port policy, `[CHOSEN, not recovered]`, preserving the
client's shared EAX calls. POSIX x64 EAX property fields are explicitly 32-bit to preserve
the library API layout.

`bf2_openal_eax_stereo_check` verifies the staged library without an audio device: under an
indoor EAX room a mono source keeps a reverb tail and a stereo source has none. Measured with
clang builds of 1.25.2 with EAX: unpatched, the stereo tail is 0.118 (the check fails);
patched, it is 0 while the mono tail stays 0.107.

On Windows the repository script builds the patched library with MSVC for both architectures and
the check passes on both (mono tail 0.107, stereo tail 0). Not yet verified by ear in the client.

The macOS CoreAudio library builds as arm64 + x86_64 with deployment target 11.0.
The x86_64 loopback measurement is mono tail 0.106802, stereo tail 0, with the stereo direct
path retained. The same result passes through the production preset parser and provider's
listener update; OpenAL accepts the native client's 72-byte source block too. Unqueue/delete
and zero-gain/update/play ordering pass without Apple's library workarounds. The unpatched
control retains the incorrect stereo tail (0.118230). These are device-free measurements;
arm64 execution and audible client behavior remain unverified.

## Mod restarts refuse option-shaped folder names

`[CHOSEN, not recovered]` Listed as a retail fix:
[A mod restart refuses a mod path that carries a command-line option](retail-fixes.md#a-mod-restart-refuses-a-mod-path-that-carries-a-command-line-option).
Retail BF2.exe `0x403E40` / `0x404010` joins the mod path
unchecked into the restart command line, without quotes. This project also carries
its online-provider option across a restart. An option embedded in a mod folder name
could therefore select a provider on the restarted process's startup command line.

The pure predicate accepts a NUL-free path only if it contains neither double quotes
nor `+` immediately followed by an ASCII letter or `?`. This is deliberately broader
than a list of registered option names: `a+b` and uppercase option spellings are refused,
while `c++ mod`, `a + b`, `a+1` and a trailing `+` remain accepted.

`SimpleParser.cpp:53-122` scans every `+`, including those inside values or quotes.
Each hit becomes an option only if a registered case-sensitive name plus a literal
space follows it. All names registered by `BF2Engine::parseParameters` begin with
an ASCII letter or `?`, so accepted paths cannot add options. An unquoted value ends
at whitespace, not at a quote or another `+`; a value beginning with a quote ends at
its next quote. Windows parses the raw restart line (`BF2.cpp:871-879`). Native clients
split it with `macos::splitCommandLine` and join the resulting argv with `joinArgs`.
Refusing double quotes prevents that split from exposing a hidden option name or
absorbing following arguments and changing their values. Without quotes, the splitter
only splits at space, tab, CR and LF, and the joiner never removes a separator or
inserts a letter after `+`. Its added quotes around vertical-tab/form-feed-containing
arguments do not create option starts. Thus accepted paths leave exactly the appended
options and their values intact, with a single `+modPath` read by the existing grammar.
This contract assumes the other restart arguments are valid; it does not validate
the independently supplied join address or profile nickname.

The stronger requirement that `+modPath` round-trip to the entire path is intentionally
not imposed. Mod names with plain spaces behave as in retail: the restarted client
reads the path up to its first space. Such suffixes cannot become another option or
the following option's value under this predicate. Names containing an option-shaped
piece behave as in retail when unguarded: that piece is parsed as an option. The guard
refuses that restart. No quoting or trimming is added to the production command line.

Both activation paths check before changing the command line, preparing credentials,
launching a process or setting the quit flag. A menu request posts a type-1 message
explaining that the mod path contains command-line syntax, and logs to stderr. A
mod-mismatch join sets message id 30 (unusable mod), logs to stderr and takes the
existing failed-join shutdown path. It checks the server's actual spelling, after
the case-insensitive installed-mod match: an inert installed `X+ONLINEPROVIDERCONFIG A`
must not admit a server's `mods/x+onlineProviderConfig a`.

There is no ABI, protocol or file-format change. `bf2_mod_restart_policy_check` links
the real parser and checks raw and native split/join restart lines, including a byte
sweep around `+`. The native split grammar in the fixture models `MacSystem.cpp:30-64`;
the check starts no engine, process or network connection.


## Completed bot schedule

[CHOSEN, not recovered] Owner decision, 2026-12-03: when `BotManager::action`
completes all five scheduled updates, its saved end iterator uses a defined tag
of -1, outside the update range 0..4. The five subsequent list moves leave the
order unchanged. A compile-time check rejects a tag that would select an update.

The original `libaidll.so` at `0x3DD6EB` (exit test `0x3DD668`) saves the current node, which can be the
list header; `0x3DD8D7..0x3DD8DD` then reads its +8 payload during rotation.
Retail's stale pool storage can accidentally select a type 0..4; otherwise five
moves leave the order unchanged. Reading through `end()` is undefined with the
current STL and can assert with checked iterators. The defined marker preserves
the current macOS and Linux order without depending on sentinel storage. Other
scheduling, budget and rotation behavior remains as recovered.

## Plain arithmetic

[CHOSEN, not recovered] Owner decision, 2026-12-02: leave BF2.exe's scrambled
arithmetic out on every platform. The image decodes operands, performs the plain
operation, calls the result dispatcher at `0x004320A0` (which returns its third
argument), then encodes the result. Other helpers construct the operation records
or compare scrambled constants. The tree computes the same operations on plain
values; it does not reproduce those records, transforms or dispatch plumbing.
This is an intentional representation change, not a recovered protection ABI.

The exact address/size/byte-digest table read by the classifier is
[`client_exclusions.csv`](../tools/tracks/client_exclusions.csv). It contains 161
protection rows: the previous 152 seeds, the dispatcher, both transforms, and
`0x004E8000`, `0x004E8120`, `0x004F2160`, `0x006BE4A0`. The four game functions
which consume protected values keep their game behavior with plain arguments.
The table also includes dispatcher `0x004CBE60` and evaluator-only argument
forwarder `0x004E33F0`; neither is a game-method identity.

`Core/IntegerTransform` and `Core/KeyValueBuffer` were used only by the combined
`integer_transform_runtime.cpp` fixture; neither had a production caller. Their
implementations, declarations and that test are removed. The latter belongs to
the isolated EA online library, classified separately as outside-library code.
Its initializer at `0x0085D650` creates an unnamed mutex for global `0x009FDCAC`;
excluding that block also omits this mutex. The interface constructor/destructor
at `0x0068BD40` / `0x0068BD50` and module-registry static destructor at
`0x0068D508` are game code, classified as generated rather than excluded library code.

## Buckets of the material cell table

`[CHOSEN, not recovered]` `MaterialManager` keeps one cell per pair of attacking and defending materials
in a chained hash table. The key is `a * 10000 + b` (`getMaterialHashKey`) and retail gives the table
10000 buckets (ELF `0x0810E480`), so the bucket of a pair is `b`: all the cells of one defending material
hang from one chain. The stock `materialManagerSettings.con` creates 5054 cells and a lookup compares
36 keys on average, 134 at most; a large mod's 8471 cells make that 47 and 161. Every damage test against
a material goes through it, several times per examined part of an object.

The table has 16381 buckets, a prime, instead. The same files then give 1.1 comparisons on average and 3 at
most. A pair keeps its cell: keys are unique, the lookup compares the whole key, and the only walk over the
buckets, `removeAll`, destroys every cell whatever the order. No layout, file or packet changes.

## One gas cloud scan a frame

`[CHOSEN, not recovered]` Every frame retail's `Player::handleGasClouds` (`BF2.exe`, ELF and dedicated PE alike) looks
the particle system manager up by name and walks every particle system to find the gas clouds, once for
each player. With 64 players and the few hundred systems of a battle that is tens of thousands of virtual
calls a frame, nearly always to find no gas.

The players of one frame share the walk (`Game/GameLogic/GasCloudScan.h`): the loop of `BF2Engine::mainLoop`
opens a scan, the first player that needs it looks at the systems, and the others go straight to the gas
clouds. Systems are added to the manager's list at any time but leave it only in its own update
(`psm_update`) and when a level is unloaded, so during that loop the list can only grow; the scan reads its
size again at each step, as retail does, and looks at what was added. Each player meets the same clouds in
the same order.
`bf2_gas_cloud_scan_check` compares both walks on random lists that grow meanwhile.

## Destroyable parts look at the polygons around them

`[CHOSEN, not recovered]` When a destroyable object appears, `QuadTree::initializeDestroyableMapPart` (ELF
`0x308860`) looks for the navigation polygons under it among all the polygons of every map: 2,000 to 17,000
a map on the `bf2` levels, 63,000 on an `aix` one, each one transformed into the object's space. The objects
of a level appear together in the first step of a round, which took 190 ms on that level.

`getPolygonsNearBoundary` keeps a box for each polygon and one for each run of 64, worked out once, and both
searches look at the polygons whose box meets the object's, half a metre wider on each side. They apply the
same tests as before to these, in the same order, so a part gets the same list of polygons.

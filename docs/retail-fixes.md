# Retail fixes

OpenBF2 follows the shipped behavior of Battlefield 2 1.50, quirks and documented defects
included ([Development guide](development.md)). This guide lists every place where it
deliberately corrects behavior that is wrong in retail, and states the rule for adding one.

## What counts as a retail fix

Retail behavior is incorrect when the shipped game does something its own design evidently did
not intend:

- a crash, a hang, a memory error or a leak;
- a security defect, such as trusting an unchecked length from the network;
- a wrong result, or a wrong or misleading message to the player or the operator;
- lost input, lost data, or a setting that does not take effect the way the game says.

A retail fix corrects that behavior and changes nothing else. The following are not retail
fixes and are not listed here:

- improvements and features, including support for systems retail never ran on, such as other
  operating systems, high-DPI or wide displays and newer hardware;
- different defaults and changes of taste;
- every change to an ABI, protocol or file-format contract;
- guards, bounds and initialization in code that has no retail counterpart, such as the ports'
  platform layers.

The first three follow the issue workflow in the [Development guide](development.md). In
recovered code, a guard, bound or initialization that retail lacks is not covered by the last
item: it is a retail fix, falls under the [memory-safety exception](macos-port.md#port-rules)
of the native ports, or follows the issue workflow.

## Rule

- **Client fix.** It needs no separate issue.
- **Server fix.** It needs no separate issue when it stays backwards compatible for retail
  clients: an unmodified retail 1.50 client connects, loads, joins, plays, disconnects and
  reconnects as it does against a retail server, and nothing it sends, receives or relies on
  changes. Any other server fix is discussed in an issue first.
- **Shared code.** A fix in code that the server also runs is a server fix for this rule.
- The pull request that makes the fix adds its entry to this guide.
- Beside the code, mark the fix `[CHOSEN, not recovered]` and name its entry here in place of an
  issue.

## Entry format

Each entry is a heading that names the fix, followed by these fields:

- **Retail:** what 1.50 does, with the evidence: the image and address, or how to reproduce it on
  retail.
- **OpenBF2:** what it does instead.
- **Applies to:** client, server or both, and the platforms.
- **Retail clients:** for a server or shared fix, why an unmodified retail client is unaffected.
- **Source:** the files, and the issue where one exists.

## Client

### A shot aimed through a camera leaves from the camera

- **Retail:** A weapon with `fire.fireInCameraDof 1`, as the guns of tanks have it, launches its round at the eye of the camera
  (`FireComp::getProjectileOrigin`), so that it goes where the crosshair is. So does the gun of who stands in his seat. The round, its
  tracer and its trail are drawn there as well: out of the roof of a tank, a metre beside its gun and four behind the muzzle, or out of
  the nose of a helicopter two metres above it. `tracerConvergeDistance` was meant for that. It works for one projectile by its name (`AAV_TYPE95guns_Projectile`), and what
  would have brought the tracer over is switched off in the code (`GenericProjectile::handleUpdate`).
- **OpenBF2:** The round itself starts and flies as before: the same hits, damage and network. What is drawn of it begins at the muzzle,
  where the weapon has its flash, or its barrel with `MultiFireComp`, and eases onto its path within 60 m, or the `tracerConvergeDistance`
  of the projectile where that is above 0. A missile that the server sends does so from where it is seen first. A camera that is more than
  15 m from its gun changes nothing. For a weapon in the hands of a soldier see the entry after the next.
- **Applies to:** Client; all platforms.
- **Retail clients:** See it as before; nothing of it goes over the network.
- **Source:** `Code/BF2/Game/Objects/Weapons/ShownMuzzle.*`, `FireComp.cpp`, `MultiFireComp.cpp`, `GenericProjectile.cpp`,
  `MissileInitEvent.cpp`; `Code/Tests/shown_muzzle.cpp`

### The first step of a shot is not drawn

- **Retail:** `BF2FrameInterpolator` notes where the moving objects are before each step of the simulation, 30 in a second, and draws
  them between there and where the step has brought them. A round that is launched during a step is not among them. It is drawn where its
  first step ends, and stands there until the next one: 9 m on its way at the 280 m/s of a tank shell, 20 m at 600 m/s. What leaves the
  barrel is never seen.
- **OpenBF2:** The place of launch is the first thing that the interpolator knows of the round of a mounted weapon and of its tracer, and of
  the tracer of a weapon in the hands of a soldier.
- **Applies to:** Client; all platforms. What is drawn only.
- **Retail clients:** See it as before.
- **Source:** `BF2FrameInterpolator::comesFrom`, `FireComp::setupProjectile`, `GenericProjectile::isSeenFrom`

### The flash comes after its shot

- **Retail:** An emitter waits one interval before its first particle. The flame of a 25 mm gun, 44 particles a second, comes 23 ms after the
  shot, its glow 45 ms, its smoke 50 ms. As the round was not drawn before its first step ended (above), nobody saw that the flame was late. A round
  that is seen to leave the barrel is on its way for 10 to 20 m before there is any fire at the muzzle.
- **OpenBF2:** What starts on a weapon when it fires has its first particle with the shot, and the others as far apart as before: the same number of
  them. One that waits longer than a tenth of a second is only so much earlier. `emitDelay` counts as it did.
- **Applies to:** Client; all platforms. What is drawn only.
- **Retail clients:** See it as before.
- **Source:** `EffectBundle::startEffects`, `WithShot`, `Code/BF2/Geom/ParticleSystem/EmissionInterval.h`, `Code/Tests/particle_emission_interval.cpp`

### Whoever shoots does not see his own tracers

- **Retail:** The round of a weapon in the hands of a soldier starts between his eyes and flies along his view, and so does its tracer. The mesh
  of a tracer is made of planes that all contain its way: he looks at their edges, and sees nothing, or a pale dot. Everybody else sees the
  tracer leave the head of the soldier who shoots.
- **OpenBF2:** The tracer is seen to leave the muzzle, where the weapon has its flash for whoever looks (`..._1p`, `..._3p`), and eases onto its
  path as above. So does the round itself when it leaves with more than 60 m/s, a rocket for one; a grenade is where it is all along. They
  start and fly as before. A tracer with `tracer.color` is made for him, too (docs/effects.md, "Tracers that shine"). The mesh of one without it
  lies behind the place where the tracer is, stretched to several metres (`tracerScaler`): it comes out of the muzzle and grows as it goes, or it
  would reach back through whoever fires.
- **Applies to:** Client; all platforms. What is drawn only.
- **Retail clients:** See it as before.
- **Source:** `FireComp::setupProjectile`, `Game/Effects/EffectMoments.cpp`, `muzzleAt`, `GenericProjectile::getVisualAbsoluteTransformation`

### Low-health warning clears on respawn

- **Retail:** In BF2 1.50 with AIX, die while the blood overlay bound to
  `PlayerHealthBlink` is visible and respawn at full health. The overlay can return
  for about two seconds. The death reset clears the health sample but leaves the
  blink output set. At full health the adaptive period is about 1.98 seconds.
- **OpenBF2:** Clear the warning and cached health on the local spawn event, before
  the blinkers can read the previous life’s sample. The next player update supplies
  actual health. Remote spawns and low-health timing during play are unchanged.
- **Applies to:** Client, all platforms.
- **Source:** `Code/BF2/Menu/HudVehicleInformation.cpp` (local spawn),
  `Code/BF2/Menu/HudBlinker.cpp` (unchanged adaptive timing).

### Detonating a projectile without a physics node

- **Retail:** A projectile whose template ends up without `hasCollisionPhysics` has no physics node. When it detonates
  by its time to live or its trigger radius with `detonation.useMMOnEndEffect 1`, the surface-effect test reads the
  node's water depth through a null pointer and the game crashes (BF2.exe 0x00618100..0x00618105). An `include` placed
  after `ObjectTemplate.activeSafe Sound ...` is enough: its physics lines then go to the sound.
- **OpenBF2:** Such a projectile counts as out of the water. Projectiles with a node are unchanged.
- **Applies to:** Client and server, all platforms.
- **Source:** `Code/BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.cpp`

### Damage overlays end at respawn

- **Retail:** In BF2 1.50 with AIX, take a lethal hit with the blood overlay visible
  and respawn at full health. Blood can reappear briefly. The HUD uses both
  `HitDirectionShow` and `PlayerHealthBlink` with a five-second fade. Hiding an
  ancestor can suspend the fade, so clearing a signal alone need not hide the picture.
- **OpenBF2:** On local spawn, clear the hit signal and its timer and discard residual
  opacity on nodes primarily bound to either damage signal. Leave configured fade
  times, unrelated nodes and other players' spawn events alone.
- **Applies to:** Client, all platforms.
- **Source:** `Code/BF2/Game/HudInformationLayer.cpp`, `Code/BF2/Menu/Bf2HudBuilder.cpp`,
  `Code/BF2/Menu/Bf2CullNode.h`, `Code/BF2/Menu/Bf2CullNode.cpp`,
  `Code/Tests/hud_logic_cull_runtime.cpp`.

### An unavailable sound slot

In the 1.50 x86 BF2Audio.dll, the lookup at 0x10016CE0 returns zero for a negative index or one
outside the active quality's limit (0x10016CEC, 0x10016D1D, 0x10016D2E). In interactive mode
or with the preload flag, 0x10016FDE calls that lookup and 0x10016FE5 reads the loaded bit at
offset 0x28 without testing the pointer. An empty bed or a slot excluded at low quality can thus
crash while switching ambience. `SoundTemplate::checkSampleAvailable` now returns null before
that read. Valid slots, loading order and the server are unchanged.

### A sound that outlives its object keeps no value of that object

- **Retail:** The last release of a sound that is still heard moves it to a snapshot, where its position, velocity and
  obstruction are frozen (`BF2Audio.dll` `0x10016620`). That function refuses a looping sound (`[sound+28h]`) and one with
  evaluators of its own (slots `+48h` and `+50h` against the template's), but never looks at the two values those evaluators
  read, `[sound+18h]` for the volume and `[sound+20h]` for the pitch. An object that lends a value and leaves the evaluator to
  the template keeps such a sound alive with a pointer into its own freed memory: the contact of a vehicle with the ground
  (`BF2.exe` `0x5F4DD0`), RotationalBundle and AirDraftEffectBundle. Each priority update of the sound engine reads it. Leaving
  a match frees the memory of all vehicles at once, and a client that gives it back to Windows stops with an access violation.
- **OpenBF2:** Both values are read while the object still exists and frozen in the snapshot, and the sound reads them there.
  It ends with the volume and pitch that it had. EffectBundle, which already took its values back before the release, is as before.
- **Applies to:** Client; all platforms. No ABI, protocol or file-format changes; the snapshot is private to the audio library.
- **Source:** `Code/BF2/Sound/SoundEngine/Sound.cpp`, `Code/Tests/eax_reverb/sound_owner.cpp` (`bf2_sound_owner_check`)

### Shared zipline ride sound detaches from a destroyed container

- **Retail:** `BfSound::getSound(name)` resolves the name to an ID and returns the stored sound
  pointer without creating an instance or adding a reference (`BF2.exe` `0x7DE1F0`,
  `0x7DF8A0`, `0x7DF7D0`). `addSound` stores one instance per name, releasing a replaced instance
  (`0x7DF980`), and BfSound releases the game sounds on destruction (`0x7E15B0`–`0x7E15D5`).
  Every ZiplineContainer binds this shared `S_ZiplineUsed` sound to its own ObjectSoundNode and
  slide-speed float (`0x5DAD72`–`0x5DADDA`). Its destructor stops playback but leaves those
  bindings (`0x5DA0A3`–`0x5DA0E5`); another container's successful entry plays the same sound
  (`0x5DB361`–`0x5DB37B`), allowing reads through the destroyed container's pointers.
  Stock content does not define `S_ZiplineUsed`; the defect requires content that defines it.
  A retail game reproduction has not been run.
- **OpenBF2:** When the destroyed container is still the sound's parent, clears the parent and
  both evaluator bindings before the container's storage is freed. A successful entry binds the
  sound to the riding container and its speed before playback. The sound remains owned by
  BfSound, and the existing playback and stop conditions are preserved.
- **Applies to:** Client; all platforms. No ABI, protocol or file-format changes.
- **Source:** `Code/BF2/Game/Objects/Game/ZiplineContainer.cpp`,
  `Code/Tests/client_effects_runtime.cpp`

### Hit direction follows the camera during fade-out

- **Retail:** Turn immediately after taking damage. BF2.exe 0x00464AA0 updates
  `HitDirectionAngle` only while `HitDirectionShow` is set. The stock
  `HudElementsHit.con` fades the picture out for another two seconds, leaving
  the arc at a fixed screen angle as the camera turns.
- **OpenBF2:** Once the trigger clears, keep the bound angle current using the
  HUD's existing camera yaw and the player's last hit bearing. This also keeps
  the value current when fully hidden, without assuming a mod's fade duration.
  The original event, timer, picture effects and reported bearing are unchanged.
- **Applies to:** Client, all platforms.
- **Source:** `Code/BF2/Game/HudInformationLayer.h` and
  `Code/BF2/Menu/HudVehicleFrontiers.cpp`.

### Empty provider no longer silences later starts

- **Retail:** BF2.exe 1.50 x86 initializes the current provider to the empty
  string at `0x4B1BFD`–`0x4B1C05`. On an initial failure, `0x4B1791` retries
  the current record without copying the requested one. The script writer at
  `0x4B1110` writes that same record. Reloading it with all other defaults
  unchanged makes the comparison at `0x4B1140` report no change. The jump at
  `0x4B1760` skips initialization and returns success.
- **OpenBF2:** An empty incoming provider uses the same default as a missing
  line before the comparison. Until one apply succeeds, save the requested
  profile. Thereafter keep saving the last applied profile. Replace an
  unrecognized provider on disk with the default. Keep the software retry,
  the initial error result and the original profile syntax.
- **Applies to:** Client, all platforms.
- **Source:** `Code/BF2/Game/AudioSettings.cpp` and `Code/Tests/audio_settings_runtime.cpp`.

### New profiles get the audio quality the memory check intended

- **Retail:** The audio-defaults initializer (`BF2.exe` 1.50 x86 `0x4B0C10`) calls the
  memory helper at `0x4B0C3F`, compares its result with 768 MB at `0x4B0C44`, and chooses
  "Low" below that threshold or "Medium" otherwise. The helper (`0x4B0B80`) calls
  `GlobalMemoryStatus` at `0x4B0BAC` through import `0x87F0C0`, reads its 32-bit
  `dwTotalPhys`, adds `0x7FFFF` at `0x4B0BB5` and shifts right by 20 at `0x4B0BBA`, then
  rounds up to a multiple of four megabytes. On machines with 4 GB or more the legacy API
  saturates at `0xFFFFFFFF`; the addition wraps and reports 0 MB, selecting "Low".
- **OpenBF2:** Reads the full physical-memory size with `GlobalMemoryStatusEx` (`ullTotalPhys`)
  on Windows, `sysctl hw.memsize` on macOS and `sysinfo` on Linux. Conversion and rounding
  use 64-bit arithmetic and clamp to the `int` range. This memory-read fix preserves the
  rounding and 768 MB threshold, so the low-memory guard no longer mistakes a modern
  machine for a low-memory one. The separate `[CHOSEN, not recovered]`
  [client audio defaults](architecture.md#client-audio-defaults) select hardware and High
  above that guard, replacing retail's software and Medium defaults. Existing profiles
  keep their saved settings when `Audio.con` is loaded; explicitly restoring defaults
  uses the corrected memory check and the new defaults. No quality row, profile format
  or network contract changes.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/AudioSettings.cpp`, `Code/Tests/audio_settings_runtime.cpp`

### Entering a profile does not stop the game for a second

- **Retail:** Every login loads the defaults of the video settings first (`LocalProfileManager::loadCurrentProfile`), and these ask the
  renderer how fast the computer is (`VideoSettings::detectVideoOptionScheme`). The answer needs the clock of the processor, which
  `RendDX9.dll` `sub_1000EE70` counts over `Sleep(1000)`, with the whole process held on one core. The menu stands still for that second.
- **OpenBF2:** The count takes 50 ms. It was always divided by the time that the performance counter says has passed, so the clock comes
  out the same, and with it the quality that is chosen.
- **Applies to:** the client on Windows.
- **Source:** `cpuBenchmarkSpeed` in `Code/BF2/RendDX9/VideoOptions.cpp`.

### Unsupported stored video mode falls back to the closest supported one

- **Retail:** `VideoOptions::setDynamicOption` accepts only entries of the enumerated resolution and
  antialiasing lists. A miss, such as a stored refresh rate the display no longer offers, raises the
  Error "Unknown DynamicOption value" (VideoOptions.cpp, line 234) and returns false (`RendDX9.dll`
  `0x1000FBE4`). A reported Error ends in `int 3` and a write to address 0 (`0x10074811`). Per
  [#4](https://github.com/kr4uzi/OpenBF2/issues/4) a fullscreen client then dies without a message.
- **OpenBF2:** A miss selects the closest listed entry. Resolution: the same size with the nearest
  refresh rate, otherwise the nearest size; on a tie the lower rate. A value that cannot be parsed
  uses the desktop mode. Antialiasing keeps the current entry, otherwise the first. One log line
  names the replacement. Retail's stop remains when nothing can be chosen. The fix does not rewrite
  the stored profile value.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/RendDX9/VideoOptions.cpp`; [#4](https://github.com/kr4uzi/OpenBF2/issues/4)

### A new NVIDIA driver is not taken for an old one

- **Retail:** The main menu asks whoever has an NVIDIA card for a newer driver when
  `isRunningWithUnsupportedDrivers` is true. It compares only the low word of the version that Direct3D
  reports, as a signed number, with 663051 (`BF2.exe` `0x00488EA0`), the low word of 6.14.10.7691. Of
  10.18.10.4358 that word is lower although the driver is ten years younger. DXVK's `d3d9.dll` reports the
  highest version there is, whose low word is -1: every start then opens with the message.
- **OpenBF2:** Compares the high word first, then the low one, both without a sign.
- **Applies to:** Client; Windows.
- **Source:** `Code/BF2/Menu/SwiffHost.cpp`

### Depth-stencil surface saved for the multisampled overlay passes is released

- **Retail:** With a multisampled back buffer, `Renderer::renderFrame` saves the depth-stencil
  surface (`GetDepthStencilSurface`), removes it for the overlay passes and restores it, but never
  releases the saved reference (`RendDX9.dll` `0x100306D2` to `0x10030AFA`): one leaked surface
  reference per frame. On the rebuilt macOS client this makes the quit fail with
  "Direct3DDevice release unsuccessful" ([#35](https://github.com/kr4uzi/OpenBF2/issues/35)); on a
  retail install that symptom is unconfirmed.
- **OpenBF2:** Releases the saved surface right after restoring it, so the device's final `Release`
  reaches zero and quitting through the game's QUIT button after a map exits with status 0.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/RendDX9/BF2Render.cpp`, `Code/Tests/macos_metal_device/msaa.inc`;
  [#35](https://github.com/kr4uzi/OpenBF2/issues/35)

### Screenshots are saved opaque instead of with the back buffer's alpha

- **Retail:** `renderer.dumpScreen` (Print Screen) copies the back buffer into an A8R8G8B8 scratch
  surface (`RendDX9.dll` `0x1000521A`, `CreateOffscreenPlainSurface` with format `0x15`) and saves
  it as `screenNNN.png` and `screenNNN.jpg`. A 32-bit fullscreen back buffer is A8R8G8B8 too
  (windowed mode takes the desktop format), and its alpha is render-pass data. On High terrain,
  the low-detail pass for every terrain node above LOD 0 (`Hi_Terrain` pass 3, `Shared_PS_LowDetail` in `Shaders_client.zip`
  `TerrainShader_Shared.fx`) returns the light-accumulation alpha, which is the dynamic-shadow
  term written by pass 7 (`DirectionalLightShadows`). The other branch of the same shader returns
  alpha 1. Shadowed terrain beyond the full-detail nodes therefore has alpha 0. The `.png` keeps
  it: a viewer shows black holes, shaped like the shadows of bushes and palms, in the middle
  distance. The `.jpg` of the same frame is correct.
- **OpenBF2:** The capture stages X8R8G8B8, so the `.png` is opaque and has the same colour as
  the `.jpg`. The rendering and the `.jpg` are unchanged.
- **Applies to:** Client; all platforms (Linux has used this since
  [#36](https://github.com/kr4uzi/OpenBF2/issues/36)).
- **Source:** `Code/BF2/RendDX9/RendDX9Draw.cpp`

### A display that goes to sleep does not stop a windowed game

- **Retail:** `rendererPresent` (`RendDX9.dll` `0x10005AE0`) reports every result of `Present` that is
  not `D3D_OK` and not one of the six errors it knows as "Present returned unknown error", which ends
  the game (the report at `0x10005B11`, the next try at `0x10005BAC`). Windows 11 answers plain
  Direct3D 9 in a window with `S_PRESENT_OCCLUDED` (`0x08760878`), a success, as soon as the display
  is off. So a game left alone in a window ends when the display goes to sleep.
- **OpenBF2:** A success is a success: the frame counts as presented.
- **Applies to:** Client and editor. No error is handled differently.
- **Source:** `Code/BF2/RendDX9/RendDX9Draw.cpp`

### A window that Windows makes smaller keeps its ground

- **Retail:** For a windowed game the function at `RendDX9.dll` `0x1000A3D0` (1.50 image with MD5
  `f22344f3e13fd2370de2cfd528b04650`) leaves the size of the back buffer to Direct3D: the arm at
  `0x1000A48C` writes the format, the window and `Windowed`, and no width or height. Direct3D takes
  the client area. The renderer's own targets have the size of the chosen mode. Windows makes no
  window larger than the screen, title bar included, so for a mode as large as the desktop the back
  buffer and the depth buffer that belongs to it are smaller than those targets. Direct3D 9 draws
  nothing with a depth buffer that is smaller than its target, and the ground is missing.
- **OpenBF2:** While the client area does not have the size of the mode, the back buffer gets the size
  of the mode by name, and Direct3D scales the picture to the window. Nothing changes when they agree.
- **Applies to:** Client; Windows.
- **Source:** `Code/BF2/RendDX9/RendDX9Init.cpp`

### Terrain colour passes no longer leave black patches in the middle distance

- **Retail:** `Terrain::drawMain` writes the terrain's depth in pass 0 (`ZFillLightmap`, ZFUNC LESS)
  and `Terrain::drawFinal` then draws the colour passes (`LowDiffuse`, `FullDetail`,
  `FullDetailMounten`, `FullDetailWithEnvMap`) with ZFUNC LESSEQUAL and no depth writes,
  `FullDetail` additively onto a cleared target. In the base game's shipped `TerrainShader_Hi.fx`,
  `Hi_VS_FullDetail` and `Hi_VS_FullDetailWithEnvMap` add `vScaleTransY.zw` after the height
  multiply. In the base game's shaders, `Shared_VS_ZFillLightmap` in `TerrainShader_Shared.fx`
  and the other terrain passes, including `Hi_VS_FullDetailMounten`, omit that term.
  Special Forces instead includes it throughout both Hi and Shared: five active assignments in
  Hi and seven in Shared, including pass 0 and LowDiffuse. That pair is consistent in retail
  and must stay as shipped. The earlier correction of Hi for every mod made Special Forces
  inconsistent: comparison against the retail client showed a two-pixel-high black strip of
  ground at one distant cell. This regression is the reason the correction requires the
  inconsistent pair, rather than just a matching Hi filename. The engine always supplies
  `vScaleTransY = (yScale, 1, 0, 0)`, so the addition is mathematically zero. On GPUs that merge
  multiply-add operations, the extra operation changes which pair can be merged, introducing
  one different rounding step. In the base game's inconsistent pair, the colour and depth
  positions then differ in their last bits.
  Colour pixels that land behind the filled depth fail LESSEQUAL and expose the cleared target
  as black patches. The geomorph band exposes this because its subtracted morph delta is nonzero.
  The same mechanism occurs with Metal and Linux DXVK, and affects retail on GPUs that merge
  multiply-add operations.
  Measurements with a real frame's constants on Intel Iris Plus 655, invariant positions and no
  depth offset: the two affected colour shaders fail at 748 of 45,528 pixels with float depth
  and 292 of 17,791 with 24-bit depth. Disabling fast math leaves those counts unchanged.
  Removing the two zero additions gives zero failures in both cases; `LowDiffuse` and
  `FullDetailMounten`, which never had the term, also give zero.
- **OpenBF2:** Corrects Hi's recognised additive height assignments in memory only when the
  resolved Hi source contains the addend and the resolved Shared source has recognised
  multiply-only height assignments and no additive ones. Shared is never rewritten. If both
  files have the addend (Special Forces), or neither does, both decoded sources reach the
  compiler byte-identical to the shipped text. This preserves retail's operations and rounding
  wherever its passes were already consistent. Unknown or missing pairs remain untouched.
  Matching tolerates whitespace between tokens and skips comments and quoted text. An
  unrecognised height assignment in either file prevents correction of that pair.

  The root and include loaders share preparation after decoding, before Windows D3DX
  compilation or native request capture. Both shipped `TerrainShader.fx` parents include
  Shared first and Hi later. A pair consists of the two literal include paths named by the
  same parent, even if they name different directories. Preparing either member synchronously
  reads the other path named by that parent before deciding. A parent naming only one member,
  ambiguous pairs and macro-generated include names are left unchanged. The paired read uses
  FileManager directly, without recursive preparation, with the decoding policy and the include
  loader's mod-prefix normalisation. Each member therefore resolves independently through the
  active mounted archive/search stack; a mod
  overriding only Hi is compared with the Shared it actually inherits. Decisions are cached
  by active `GSModDirectory`, both include paths and decoding policy, and discarded on
  shader reload or manager teardown. A mutex covers lookup, paired reads, publication and clearing.
  Parent buffers belong to a synchronous compiler invocation on its calling thread; nested
  invocations restore the prior context and different threads have separate contexts.
  Each opened buffer records its originating file and decoded bytes. A null parent uses
  the compile's root; an owned pointer uses the recorded parent; a foreign compiler pointer
  falls back to the recorded root without dereferencing the unknown pointer. A root without
  a literal terrain pair leaves that include unchanged. Each shader-load log reports
  `corrections` (source buffers rewritten, not individual assignments) and parent provenance.
  DiceEffect's expansion also establishes a scope: its original include pattern accepts
  `.fx` files, so it can name the terrain pair. Its splices retain the logical parent
  independently of the replaced allocations, preserving both include names after the
  first sibling has been expanded. Its later compile body has no retail references.
  Missing/short paired reads are retried next time.
  Windows compiler checks must append the runtime terrain-quality defines
  (`terrainQualityDefines`, shared with `updateShaderDefines`): the
  static vocabulary alone selects Low and never opens Hi. The production pair
  decision can still be inconsistent while no opened buffer needs rewriting.
  `bf2_terrain_pair_d3dx_check` reports that decision and the reason for each
  preserved or rewritten buffer, and covers Low, medium and high quality. Its
  include IO, filter profile and compiler entry point are among the parts the check
  supplies itself; see
  [runtime math](tracks/client/runtime-math.md#device-free-checks).
  For the stock archive script, only the active mod's shader archive is mounted;
  both shipped terrain members are present there. A check must not silently supply
  an absent archive member from an unmounted base archive. Inherited-member tests
  model an explicitly layered mount stack, rather than the stock xpack mount.
  Native effect cache keys hash the prepared root and include bytes: applying versus withholding
  the correction changes the Hi bytes and therefore the key; unchanged pairs retain their shipped
  source identity. The terrain effect has no other compiled cache. Content files on disk remain
  untouched. Device-free checks cover both load orders, per-mod decisions, inherited Shared,
  unchanged pairs, reload invalidation and native cache identity; rendered output still needs
  a comparison with retail.
  Terrain colour passes leave `D3DRS_DEPTHBIAS` untouched and retain retail ordering:
  `renderWorldPassBegin` draws main terrain and water (RendDX9 PE `0x100E0E50`); after world
  objects, `renderWorldPassEnd` draws terrain colour and the surrounding ring (`0x100E10C0`).
- **Applies to:** Every client platform. Rendering only; retail servers, unmodified retail clients,
  network protocols and content file formats are unaffected.
- **Source:** `Code/BF2/RendDX9/ShaderSource.h`, `Code/BF2/RendDX9/ShaderManager.cpp`,
  `Code/BF2/RendDX9/Effect.cpp`

### The effect parameter snapshot zeroes its description before the query

- **Retail:** `Effect::snapshotParameterValues` calls `GetParameterDesc` into an uninitialized
  `D3DXPARAMETER_DESC`, ignores the result and stores `desc.Bytes` as the pending value's size
  (`RendDX9.dll` `0x1001E59B`, `0x1001E5AA`). When the query fails, for example for an unbound
  handle, the size is whatever the stack held, and the later flush passes it to `SetValue`. The
  snapshot runs when an effect is rebound. A failing query in a retail session was not shown.
- **OpenBF2:** Zeroes the description first, so a failed query records size 0. Successful queries
  behave as in retail.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/RendDX9/Effect.cpp`

### An atlas index (.tai) line with missing numbers reads them as zero

- **Retail:** The texture atlas index reader (`RendDX9.dll` `0x10015970`) extracts each line's two
  offsets and its size into four float locals it never initializes (extractions at `0x10015C45` to
  `0x10015CAF`, copied into the entry from `0x10015CB5`). A failed extraction leaves its target
  unchanged (`msvcp71.dll` `0x7C3C0ABA`), so a malformed line stores stack garbage on the first line
  and the previous line's values afterwards.
- **OpenBF2:** The four numbers start at zero for every line, so a number the line does not supply
  is zero. Well-formed files read identically.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/RendDX9/TextureAtlas/TextureAtlas.cpp`

### A repeated atlas name releases the page it replaces

- **Retail:** The `.tai` loader of `RendDX9.dll` takes a reference to the page texture of every line
  and stores it in the entry of the line's name. A name that occurs twice overwrites the entry
  without releasing the page it held: `0x10015F49` (lookup) to `0x10015F65` (store) in the 1.50
  image with MD5 `f22344f3e13fd2370de2cfd528b04650`. The stock indexes never repeat a name. AIX's
  `MemeAtlas.tai` repeats 20, and three others comment lines out with `rem`, which the loader takes
  for a name because only `#` starts a comment. The textures left over keep the Direct3D device
  alive when the renderer closes. Read from the code, not run on retail; the rebuilt client ended
  with the fatal message "Direct3DDevice release unsuccessful".
- **OpenBF2:** The loader releases the page that the new line replaces. The last line still wins.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/RendDX9/TextureAtlas/TextureAtlas.cpp`

### 3D water animates continuously instead of jumping at every cycle

- **Retail:** For 3D water `Terrain::updateWaterConstants` writes
  `WaterCycleTime = frac(GlobalTime / waterAnimSpeed)` (`RendDX9.dll` `0x100DBB52`). The stock
  shader `RaShaderWaterBase.fx` offsets the water texture by `WaterScroll * WaterCycleTime` and by
  `WaterCycleTime * 10 + 0.7 u + 1.13 v`, so the surface jumps each time the value wraps.
  [B2BF/OpenBF2 #69](https://github.com/B2BF/OpenBF2/issues/69) records the jump on retail: every 25
  to 30 seconds on the two maps it names.
- **OpenBF2:** The 3D arm divides a double-precision copy of `GlobalTime`, advanced wherever
  `GlobalTime` is, by `waterAnimSpeed` and writes the result modulo 1000 cycles: the same speed,
  with a wrap only after hours, which keeps the float constant precise. The 2D water, which uses the
  value as a 0 to 1 frame blend, stays retail. Special Forces maps are included.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/TerrainDraw.cpp`, `Code/BF2/RendDX9/BF2Render.cpp`;
  [#30](https://github.com/kr4uzi/OpenBF2/issues/30);
  [B2BF/OpenBF2 #69](https://github.com/B2BF/OpenBF2/issues/69)

### Water cells beyond the 256-entry parameter ring are skipped

- **Retail:** `Terrain::drawWaterCell` (`RendDX9.dll` `0x100DC400`) allocates a ring of 256
  object-parameter records of 548 bytes, takes entry `cursor++` for every cell and fills it, with no
  bound on the cursor; only the grid pass sets the cursor back to 0. A pass that draws more than 256
  water cells writes past the allocation. Not reproduced on retail:
  [#33](https://github.com/kr4uzi/OpenBF2/issues/33) expects the limit to be reached at extreme
  views.
- **OpenBF2:** `drawWaterCell` returns before any allocation or ring access once the cursor has
  reached 256. The cells beyond the limit stay undrawn in that pass, so water can be missing at
  extreme views; entries already queued are kept. `drawWaterGrid` resets the cursor as before. The
  guard applies in every mod.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/TerrainDraw.cpp`, `Code/BF2/Geom/Terrain.h`, `docs/widescreen-hud.md`;
  [#33](https://github.com/kr4uzi/OpenBF2/issues/33)

### New rain particles start with cell 0 and group 0

- **Retail:** `RainManager::setParticleCount` (`RendDX9.dll` `0x10159F00`) grows the particle vector
  with a fill value of which only the position is written; cell and group keep whatever the stack
  held. `buildPointBuffer` (`0x10159960`) uses cell as an unchecked index into the 216 per-cell
  counters, and `setRenderMode` reaches it without scattering the particles first. Which call order
  a retail session produces was not shown.
- **OpenBF2:** The fill value has cell 0 and group 0, so a buffer built before the particles are
  scattered counts them in cell 0.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/Rain/RainManager.h`

### An emitter of particles comes to an end

- **Retail:** The emitters of sprites, meshes and water particles (`RendDX9.dll` `0x1017E2F0` for the last one) take one over their
  frequency for the time between two particles, and add it to a clock, a float, until that has caught up. The frequency is multiplied by
  the intensity of the emitter, which goes by the speed of the vehicle. With a speed that no vehicle has, from the state that a server
  sends, no time is left between two of them, the clock stands still and the picture never comes. The same happens without any mistake
  to an emitter that has run so long that its clock no longer notices what is added: with a thousand particles a second, after a
  little more than nine hours.
  With a speed that is no number the time of the emitter is none either, and each of its particles goes on for two billion steps.
- **OpenBF2:** The time between two of them is at least one step of the clock, and at least a hundred thousandth of a second. All others
  are what they were. An emitter whose time is no number, or goes backwards, stands still.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/ParticleSystem/EmissionInterval.h`, `ParticleInstanceType0Emission.inl`, `ParticleInstanceType1Emission.inl`,
  `ParticleInstanceType4Emission.inl`, `ParticleInstanceType0Update.inl` to `ParticleInstanceType4Update.inl`;
  `Code/Tests/particle_emission_interval.cpp`

### A vehicle that is another one on the server ends no game

- **Retail:** The state of what a player steers comes with its length, and the client compares it with what it has read
  (`GhostManager::readControlObjectState`, "Size differs bits read" and "state bits differs read"). When a file of the mod is another one on
  the server, a vehicle with more health or one more wheel for example, the two are not the same. That is an error of type 6: the game
  closes as soon as the player sits in that vehicle. So it does for a list of objects that breaks off, "Failed to receive ghostmanager".
- **OpenBF2:** The client goes on behind the state, for which its length is there, and says once for each kind of vehicle in
  `OpenBF2.log` that the files are not the same. A list that breaks off ends the connection.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/Common/GhostManager.cpp`

### A reissued order nametag no longer writes into the callers' stack

- **Retail:** `NametagManager::addTouchItem`, when the order's item already exists, calls
  `OrderNametagItem::setOrder` on the address of its local item pointer instead of the item
  (`RendDX9.dll` `0x10131103`; `0x101311DE` in the overload that takes an object). `setOrder`'s
  stores at `+0xC0` to `+0xFF` then land in the callers' stack frames, and the object overload also
  releases a reference through the stack word at `+0x100`. The item keeps its old order.
- **OpenBF2:** Makes no call on that path. The existing item keeps its old order as in retail, and
  the stack is not written.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/NametagManager.cpp`

### Two icon sets may use one nametag texture

- **Retail:** `nametags.setTexture` takes a reference to its texture and creates one vertex buffer
  for all the icons of the call. `NameTagRenderer`'s destructor releases them once per distinct
  texture (`RendDX9.dll` `0x101B3699` to `0x101B36F6` in the 1.50 image with MD5
  `f22344f3e13fd2370de2cfd528b04650`), so a second call that names the same texture keeps its
  reference and its vertex buffer. The stock script names each icon texture once; AIX uses
  `playerMedic` for `ICMedic` and `ICRank`. What is left over keeps the Direct3D device alive when
  the renderer closes. Read from the code, not run on retail; the rebuilt client ended with the
  fatal message "Direct3DDevice release unsuccessful".
- **OpenBF2:** The destructor releases once per vertex buffer, which is once per call.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/NameTagRenderer.cpp`

### The Swiff line-strip draw is bounded to its scratch array

- **Retail:** The Swiff line-strip draw transforms `count` vertices of 12 bytes each into a static
  scratch array with no bound on `count` (`RendDX9.dll` `0x101547B0`). The array at `0x1025E9E0` is
  at most 0x1000 bytes, 341 vertices: the next static any relocation refers to is at `0x1025F9E0`. A
  longer strip overwrites the statics behind it. The largest count the Flash player passes was not
  determined.
- **OpenBF2:** Uses a scratch array of 10002 vertices and clamps the count to it; a longer strip is
  cut. The capacity is chosen, not recovered, and is larger than the shipped one.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/SwiffRender.cpp`

### The Swiff font key is built without a fixed stack buffer

- **Retail:** `SwiffRender`'s `createFont` slot (`RendDX9.dll` `0x10152EE0`) builds the cache key
  `<name>_<size>` with `sprintf` into a 256-byte stack buffer. A font name of about 250 characters
  or more overruns it. Not reproduced with shipped content.
- **OpenBF2:** Builds the key in a `std::string`; only the number goes through a bounded format.
  Keys for names that fit are byte-identical.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/GeomMisc/FontSystem/SwiffFont.cpp`

### The DifFont file readers start from zeroed values

- **Retail:** The `.dif` font readers extract into locals that are never initialized: `readHeader`
  (`RendDX9.dll` `0x100A34D0`) puts the first name byte back whether or not it was read, and
  `readGlyphs` (`0x100A41B0`) and `readKerning` (`0x100A4120`) insert a row built from the count and
  fields as they stand. A file that ends inside the first glyph or kerning row can yield an entry
  built from stack contents. Not reproduced with a real file.
- **OpenBF2:** The name buffer, the counts and the row values start at zero, so a row that is cut
  short is built from zeros or from the previous row, never from stack contents. Complete files
  parse identically.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/GeomMisc/FontSystem/SwiffFont.cpp`

### MemeTexture::applyCanvas no longer writes before the locked pixels

- **Retail:** `MemeTexture::applyCanvas` (`RendDX9.dll` `0x10088AA0`) walks the pixels shifted by
  one: each of its seven operation loops starts at the last pixel, steps back before it writes and
  runs once per pixel. It therefore writes pixels n-2 down to -1, reads the source byte at -1 and
  never writes the last pixel. The write at -1 lands in the four bytes before the locked texture
  bits.
- **OpenBF2:** Runs the same walk from n-2 down to 0 and omits the step at index -1 in every build.
  The last pixel stays unwritten, as in retail.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/GeomMisc/MenuRend/MemeTexture.cpp`, `docs/macos-port.md`

### Menu natives split list and server-row ids with bounded reads

- **Retail:** `getListEntries` splits its list id with the `sscanf` format `"%s %s %s %s"` into four
  256-byte globals (`SwiffPlayer.dll` `0x10022783`). Five server-row natives split
  `<address> <queryPort> <hostPort>` with the format `"%s %d %d"` into 260-byte stack buffers
  (helper `0x100508D0`; `0x10051B82`, `0x100549D8`, `0x10054C31`) and use the two numbers
  uninitialized when the id holds fewer. An over-long token overruns the buffers. No over-long id is
  known from a retail session.
- **OpenBF2:** The list id is split at spaces by a bounded loop into strings that start empty on
  every call. The row id is read with a width of 259 characters into a zeroed buffer, and missing
  numbers are zero.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp`,
  `Code/BF2/External/gameswf/SwiffPlayer/SwiffNativesRecovered.inl`

### PlayerStats.getFavouriteName bounds its name-table index

- **Retail:** `dice.bf2.PlayerStats.getFavouriteName` indexes its kit, vehicle and weapon name
  tables with the favorite index of the fetched stats record. Each arm compares the index with -1
  only and then uses `index * 28 + table` as a string (`SwiffPlayer.dll` `0x1005B382`, `0x1005B40E`,
  `0x1005B49A`), so any other index outside a table reads beyond it. Per the recovered host code the
  index is the stats service's answer; no out-of-range answer was shown.
- **OpenBF2:** An index outside a table, negative or past its end, answers the single space that -1
  answers. In-range indexes behave as in retail.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp`

### Leaderboard natives stay inside their cache and request tables

- **Retail:** For kits, vehicles and weapons `SwiffPlayer.dll` indexes the leaderboard cache by
  board with no bound: the row builder (`0x10014230`, `0x10014464`, `0x10014694`) and
  `getNumPlayersInLeaderboard` (`0x1005BEE0`), whose request tables (`0x100DDB58`) run into string
  bytes after 26 entries. A board past the cache reads stack memory as rows or as a count. The
  players list sends an unset profile id when no profile is active (`0x1002C1EA`). Not shown with
  the shipped menu.
- **OpenBF2:** A group above 30 builds no rows and reports 0 players and an empty date. A request
  past the 26 table entries fetches nothing; inside the tables the neighboring entries are still
  used, as in retail. Without a profile the players list starts from -1 and skips that player.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp`

### Haptic threshold getters search only the three threshold names

- **Retail:** The 20 `HapticSettings` threshold getters, such as `getPhysicsSOLDIERTransition`
  (`SwiffPlayer.dll` `0x1003A570`), compare the name against 13 slots of 28 bytes (bound `0x16C` at
  `0x1003A5DE`) of a table that holds three strings (`0x100F3870`); the setters stop after three.
  Any other name is compared against ten slots of unrelated globals, and a match there passes an
  index from 3 to 12 to `HapticSettings`. Not shown with the shipped menu.
- **OpenBF2:** Getters and setters search only the three names. Any other name gives -1, the level
  retail passes when nothing matches; the three names behave as in retail.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/External/gameswf/SwiffPlayer/SwiffNativesRecovered.inl`

### A command-line join uses the +password value

- **Retail:** `BF2Engine::joinServer` (`BF2.exe` `0x405C10`) overwrites the `GSPassword` setting,
  which `+password` fills, with the menu's join password (`0x405D80` to `0x405DA7`). Only the menu's
  password dialog sets that: the `joinCommandlineServer` native (`SwiffPlayer.dll` `0x1004D740`) and
  the shipped menu movies never copy the command-line password into it, so `+password` is lost on a
  `+joinServer` start. The refusal by a passworded server was not reproduced on retail.
- **OpenBF2:** The `joinCommandlineServer` native copies the command-line password into the menu's
  join password when that is empty, before it joins. A password entered in the menu still wins.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/External/gameswf/SwiffPlayer/SwiffPlayer.cpp`,
  `Code/BF2/Game/Main/BF2Engine.cpp`

### Joining without a CD key disconnects instead of crashing

- **Retail:** `GameClient::handleChallenge` (`BF2.exe` `0x4D1CF0`) translates the stored CD key
  before it tests the result. For an empty key `translateCdKey` (`0x59F6A0`) still protects it:
  `protect` allocates no blob for an empty string, and `writeHex` reads through the null blob
  pointer (`0x5B040B`). The client faults at the first challenge and never reaches its own
  disconnect with reason 7. Read from the image; seen on the rebuilt macOS client, not on a retail
  run.
- **OpenBF2:** `translateCdKey` answers an empty string for an empty key, so `handleChallenge`'s
  existing empty-key test runs and the client disconnects with reason 7.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/MatchMaking/Client/CdKeyStore.cpp`,
  `Code/Tests/macos_protected_data/protected_data_check.cpp`;
  [#59](https://github.com/kr4uzi/OpenBF2/issues/59)

### Activating a profile without characters does not read an unconstructed value

- **Retail:** `PlayerProfile::activateFirstCharacterProfile` (`BF2.exe` `0x7C0510`) takes the first
  node of the character map and passes its value's name to the lookup with no test for an empty map.
  With no characters that node is the map head, whose value was never constructed. Its caller
  (`0x7BFCA0`, the `Profile.activatePlayerProfile` command in the recovered source) runs it for any
  profile found, also one without characters. Not run on retail.
- **OpenBF2:** With no characters an empty name is passed, which finds nothing and clears the active
  character.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/ProfileConsoleBindings.cpp`

### The spawn map node initializes the flag its update reads first

- **Retail:** `Bf2MenuMapNode`'s constructor (`BF2.exe` `0x780180`) never writes the byte at
  `+0x68D`, but `update` tests it (`0x77C48F`) ahead of its own stores; only the derived mini-map
  node's constructor clears it. The node's block comes from `bf_malloc`, which does not clear it, so
  retail runs on whatever the block held. Seen on the macOS port, not on retail: a non-zero byte
  kept the first spawn screen's map at its mini size without the DONE/SUICIDE row.
- **OpenBF2:** The constructor sets the byte to false, the value the derived mini-map node's
  constructor stores.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/Bf2MenuMapNode.cpp`, `Code/BF2/Menu/Bf2MenuMapNode.h`

### Map icons are drawn for texture handles with the top bit set

- **Retail:** `Bf2MenuMapNode::paintMapIcon` (`BF2.exe` `0x7746E0`) and the mini map's version
  (`0x7CF020`) return without drawing when the texture handle is `<= 0` as a signed 32-bit value. A
  handle is the address of the texture object (`Ref2System::loadTexture`, `0x7AD240`) and `BF2.exe`
  is large-address-aware, so an address above 2 GB counts as no texture. Upstream reports map icons
  that vanish when memory use is high; not reproduced.
- **OpenBF2:** Both functions take the handle as an unsigned pointer-sized value and return only
  when it is 0. Other handle tests, such as the one that collects strategic-object icons, stay
  signed.
- **Applies to:** Client; all platforms. The two tests differ only for a 32-bit handle of 0x80000000
  or above. The x86 client is not linked large-address-aware and 64-bit addresses never have the top
  bit set, so no client built from this tree shows a difference today.
- **Source:** `Code/BF2/Menu/Bf2MenuMapNode.cpp`, `Code/BF2/Menu/Bf2MiniMenuMapNode.cpp`; from pull
  request [B2BF/OpenBF2 #36](https://github.com/B2BF/OpenBF2/pull/36)

### A show variable no longer overwrites a logical show condition

- **Retail:** `hudBuilder.setNodeShowVariable` (`BF2.exe` `0x79A440`) rebinds the condition of a
  node that already has one. It checks only that the condition is some `dice::meme::Data`
  (`0x79A4FF`) and calls virtual slot `+0x70` with the HUD system and the variable (`0x79A514`). In
  a plain condition that slot binds the variable (`0x94B168` to `0x82DEA0`); in one made by
  `hudBuilder.setNodeLogicShowVariable` it stores the two operands (`0x932848` and `0x932A28` to
  `0x794D50`). A logical condition followed by a show variable therefore gets the `Ref2System` and
  a `bool*` as operands. `NotData::getFloat` (`0x82E990`) then calls
  `Ref2System::createInputStream` (`0x935410` `+0x5C`, `0x7AD510`) and tests whatever that leaves
  in the floating-point register, so chance decides whether the node shows. When the HUD closes
  (`0x82A660`), the deletion walk destroys the `Ref2System` it runs in, because that object has no
  name (`0x80D430`, tested at `0x83BCC8`). Read from the code, not run on retail. The rebuilt
  client ended with an access violation at every quit through the menu with AIX, whose
  `CPInterfaceItemsV2` and `Su25LaserArmed` use that order. The stock HUD never does.
- **OpenBF2:** The variable becomes a condition of its own around the first one, and the node shows
  when both hold. The function already does that when the existing node holds no condition, and
  `NOT` and `EQUAL` always do. Two plain show variables in a row still replace each other.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/Bf2HudBuilder.cpp`. Test `Code/Tests/hud_logic_cull_runtime.cpp`.

### HudChat::addPlayerMessage drops a chat message that has no player

- **Retail:** `HudChat::addPlayerMessage` (`BF2.exe` `0x79F3E0`) tests the player for null only
  around the ignored-player query (`0x79F3EF`) and then calls the player's `getName` unconditionally
  (`0x79F442`), so a message without a player crashes the client. `HudChat::addMessage` passes a
  null player for message kind 1 (`0x79E7D0`); whether that arm or another caller is reached in play
  was not established.
- **OpenBF2:** A message without a player is dropped at the top of the function. With a player the
  function is unchanged.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/HudChat.cpp`; [#30](https://github.com/kr4uzi/OpenBF2/issues/30)

### Incoming voice datagrams shorter than their trailer are rejected

- **Retail:** `BF2VoipClient::handleIncoming` (`BF2.exe` `0x451640`) reads the sender id at
  `packet + length - 2` and the frame stamp two bytes before it; `VoipClient::handleIncoming`
  (`0x736F60`) reads a dword and a word the same way. Neither tests the length, and the receive
  loops hand them every datagram of one byte or more. A datagram shorter than its 4- or 6-byte
  trailer makes them read before the start of the receive buffer, and a zero or negative payload
  length can reach playback.
- **OpenBF2:** Both parsers return false before touching the packet unless the length exceeds the
  trailer and the payload is a whole number of codec frames of a positive size. A rejected datagram
  leaves the sender output untouched and notifies neither playback nor the HUD. Datagrams that carry
  whole frames are parsed as before.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/VoipClient/BF2VoipClient.cpp`,
  `Code/BF2/Game/VoipClient/VoipClient.cpp`, `Code/Tests/voip_client_runtime.cpp`;
  [#26](https://github.com/kr4uzi/OpenBF2/issues/26)

### Microphone source selection sizes its value buffer by items and channels

- **Retail:** The mixer code that makes the microphone the recording source (`BF2.exe` `0x735EA0`)
  allocates one 4-byte entry per MUX item, does not test the result, and passes that buffer to
  `mixerGetControlDetails` with `cChannels * cMultipleItems` entries requested; `cChannels` is the
  line's channel count unless the control is uniform. For a non-uniform MUX on a multi-channel line
  the API may write past the allocation. Not reproduced on hardware.
- **OpenBF2:** Allocates items times channels entries for the value query and returns false when the
  allocation fails. The list-text buffer that is queried next keeps retail's size of one entry per
  item.
- **Applies to:** Client; Windows x86 and x64. The macOS mixer backend has no MUX control and Linux
  has no mixer, so the allocation is not reached there.
- **Source:** `Code/BF2/Game/VoipClient/VoipMixer.cpp`

### Server logo URLs cannot leave the logo cache

- **Retail:** `ServerLogoManager::parseUrl` (`BF2.exe` `0x4C3550`) splits a logo URL at `/` and
  takes every part as a cache path component; it does not test for `..` or backslashes.
  `ServerLogoManager::download` (`0x4C3120`) ignores parseUrl's answer (the call at `0x4C3164`),
  deletes `<home>\LogoCache\<directory><file>`, creates the directory chain and downloads the URL
  into it. A server's sponsor or community logo URL can therefore delete and write files outside
  the cache folder, the sponsor logo already when the server is selected in the browser (Luigi
  Auriemma, "Refractor 2 Client URL Directory Traversal", bf2urlz, 2010; reported for 1.50).
- **OpenBF2:** parseUrl refuses a URL with a part that is only dots and spaces, or that contains a
  backslash or a control character. download returns false for a refused URL before it touches a
  file, and getCachedPath refuses it as before, so the logo is not shown. Other URLs are split and
  cached as before; a colon (`host:port`) stays allowed.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/ServerLogoManager.cpp`, `Code/Tests/server_logo_url_runtime.cpp`

### GroundEffectBundle plays the effect of the ground material it hits

- **Retail:** A GroundEffectBundle (stock: `geb_tank`, material 66, on the tank and artillery
  barrels) casts a ray of `maxTriggerDistance` metres below itself when it starts and finds the hit
  object face's material or the terrain's (`BF2.exe` `0x646B60`, ELF `0x8202AB0`), but then asks the material
  manager for the effect of the cell (own material, 0) (`BF2.exe` `0x646D05` to `0x646D1D`, ELF
  `0x8202CF6` to `0x8202D1F`). So it always plays that cell's effect (stock: `e_geb_tank_generic`),
  although `materialManagerSettings.con` gives cells (66, n) separate effects for water, sand,
  gravel, dirt, mud and leaves. Reported for retail by a Project Reality modder in
  [B2BF#93](https://github.com/B2BF/OpenBF2/issues/93).
- **OpenBF2:** Asks the cell (own material, hit material). A Soldier hit leaves the hit material
  at -1, and like any material without its own cell it falls back to (own material, 0), so those
  hits play the effect retail plays.
- **Applies to:** Client; all platforms. The dedicated server never creates the object.
- **Source:** `Code/BF2/Game/Objects/Fx/GroundEffectBundle.cpp`

### The kit shown on the spawn screen is requested with the spawn

- **Retail:** The spawn screen keeps the last selected kit across rounds and servers
  (`HudKitSelection`, whose reset at `BF2.exe` `0x7A1E10` keeps it) and shows it as selected after a
  join, but the server gives a new player kit 2 (`ServerGameLogic::_createPlayer`, Linux ia-32
  server `0x8101400`). The kit is sent only by a click on a kit (`HudKitSelection::selectKit`) or
  after a death (`BF2HudManager::onSpawn`, `0x751560`); the Spawn button (`BF2HudManager::setDone`,
  `0x74F180`) sends only the spawn group.
  The first spawn after a join therefore uses kit 2 while the screen shows another kit.
  Reproduced with a retail client on retail and OpenBF2 servers
  ([B2BF/OpenBF2 #34](https://github.com/B2BF/OpenBF2/issues/34)).
- **OpenBF2:** `setDone` calls `selectKit` with the shown kit before it sends the spawn group. As
  on a click, the request is sent only when the player's kit differs, with the player's chosen
  unlock level for that kit.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/BF2HudManager.cpp`

### A mod restart refuses a mod path that carries a command-line option

- **Retail:** A mod switch and a join of a server that runs another mod restart the client with a
  command line into which the mod path is joined unchecked and without quotes (`BF2.exe`
  `0x403E40`, `0x404010`); for a join, the path is the one the server reports. The restarted
  process scans its whole command line for `+`, inside values too, and takes every registered
  name that follows one as an option. A mod path that contains such a name therefore adds or
  replaces an option of the restarted client, for example the server it joins.
- **OpenBF2:** The restart is refused for a mod path that contains a NUL, a double quote, or a `+`
  directly followed by an ASCII letter or `?` (every registered option name starts with one). A
  mod switch reports it in the menu; a join reports the mod as unusable, as for a missing mod.
  All other paths restart as in retail. The rule and its proof are in
  [Mod restarts refuse option-shaped folder names](reconstruction-choices.md#mod-restarts-refuse-option-shaped-folder-names).
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/Main/ModRestartPolicy.h`, `Code/BF2/Game/Main/BF2Engine.cpp`,
  `Code/Tests/mod_restart_policy.cpp`

### Sounds keep their Doppler shift with OpenAL Soft

- **Retail:** `OpenALSample`'s constructor sets the per-source EAX 3.0 Doppler factor to 0
  (`BF2Audio.dll`, the store `mov [esi+70h], eax` with eax = 0 beside the 0.25 and 1.5 occlusion
  ratios), and every update sends that block with `EAXSet(EAX_ALLPARAMETERS)`. The shipped Creative
  `BF2OpenAL.dll` 2.1.8.1 ("Generic Software", EAX 3.0 emulated) accepts the call and ignores the
  field: a source 10 m ahead approaching at 100 m/s plays at 1.411 times its rate with a factor of 0
  or 1, as the global Doppler factor 1 predicts. OpenAL Soft 1.25.2 applies the per-source factor,
  so the same source plays at 1.005: no sound in the game shifts.
- **OpenBF2:** The per-source factor is the EAX default of 1, which gives OpenAL Soft the retail
  result (1.413 in the same measurement). `sound.dopplerEffect` still scales it.
- **Applies to:** Client; all platforms with EAX.
- **Source:** `Code/BF2/Sound/SoundEngine/OpenALSample.cpp`

### Reviving a body without a player skips its nametag refresh

- **Retail:** `Soldier::stopManDownEffect` passes the occupying player to
  `NametagManager::addTouchItem` without a null test, and `addTouchItem` dereferences it. Reviving a
  downed body whose player has respawned elsewhere or left crashes every client that sees it.
  Project Reality's client skips the refresh on every revive (`PRBF2.exe` `0x5A5DFC`, read by
  emilekm; not read here).
- **OpenBF2:** The refresh is skipped only for a body without a player.
- **Applies to:** Client; all platforms.
- **Retail clients:** Client only; nothing on the wire changes.
- **Source:** `Code/BF2/Game/Objects/Game/Soldier.cpp`; from emilekm/OpenBF2 `feat/client-pr`
  (`9d7c277c`)

### A remote item switch to a slot the client lacks waits for the next update

- **Retail:** `SoldierNetworkable` applies the server's active item slot with `Soldier::enableItem`,
  whose "enableItem(), wrong index:" check emits Error and ends the client (`BF2.exe` `0x5A8DC6`).
  The server's soldier state can name a slot the client has not created yet. Project Reality's
  client turns the check into a failed return (`PRBF2.exe` `0x5A8D8C`, read by emilekm).
- **OpenBF2:** An index other than -1 that is not a created slot is skipped for that update, with one
  stderr line; the next update repeats it. The check stays for every other caller.
- **Applies to:** Client; all platforms.
- **Retail clients:** Client only; nothing on the wire changes.
- **Source:** `Code/BF2/Game/Objects/Networkables/SoldierNetworkable.cpp`; from emilekm/OpenBF2
  `feat/client-pr` (`52e1b322`)

### A player name or id clash on join does not end the client

- **Retail:** `CreatePlayerEvent::executeClient` emits Error "Failed to create requested player"
  when `PlayerManager::createPlayer` refuses the server's player (`BF2.exe` reference `0x53BD80`),
  which ends the client. The server's names and ids are unique, so a refusal means the client still
  holds a player the server dropped. Project Reality's client works around it (bindiff
  "DuplicateNameCrash", read by emilekm).
- **OpenBF2:** On an id clash the event is skipped; on a name clash the player is created with the
  server's suffix ladder (`Name_<id>`, then `Name_<n>`). Both are logged to stderr.
- **Applies to:** Client; all platforms.
- **Retail clients:** Client only; nothing on the wire changes.
- **Source:** `Code/BF2/Game/GameEvents/CreatePlayerEvent.cpp`; from emilekm/OpenBF2
  `feat/client-pr` (`e12cbeac`)

### Wheels and tracks no longer spin too fast on a client

- **Retail:** When server state arrives, the client re-simulates its acknowledged ticks
  (`GameClient::handleControlObjectState`). `PhysicsSpring::rotateWheel` advances the wheel angle in
  every re-simulation, and the replay never rolls that angle back, so one real tick turns a wheel
  more than once. Wheels and tank tracks on the client spin about 1.5x their true speed at 30 Hz on
  localhost (a log measured 15 rad/s for a true 10 rad/s), and more with ping.
- **OpenBF2:** The replay sets a flag (`Core/PredictionReplay.h`) and `rotateWheel` does nothing
  while it is set, so the wheel turns only on the real tick and matches the vehicle's speed.
- **Applies to:** Client; all platforms.
- **Retail clients:** Client only; the wheel angle is drawn locally and is never sent. Nothing on
  the wire changes, so retail clients and servers are unaffected.
- **Source:** `Code/BF2/Core/PredictionReplay.h`, `Code/BF2/Game/GameClient/GameClient.cpp`,
  `Code/BF2/Physics/PhysicsSpring.cpp`

### The wind fades out when it is turned off

- **Retail:** `BfSound::updateWind` stops the wind with `ISound::stop`. The shipped `S_Wind` has
  `stopType 1`, so the voice plays its loop to the end, and its volume still follows the listener's
  speed until then. Entering a vehicle with a `listenerObstruction` above zero turns the wind off:
  driving away in the next seconds brings the wind up with the speed, then it cuts off where the
  loop ends.
- **OpenBF2:** A stop fades the wind out over `sound-wind-fade` seconds (0.3 by default), then
  stops the voice at once; a start during the fade brings it back up from where it was.
  `vars.set sound-wind-fade 0` keeps the retail stop.
- **Applies to:** Client.
- **Source:** `Code/BF2/Sound/BfSound.cpp`

### The enemy's radio messages are no longer heard

- **Retail:** `Game::playbackRadioMessage` (`BF2.exe` `0x4441D0`) plays the sender's nearby speech
  when it can; otherwise it plays the radio sample with `VoiceMessages::playRadioMessage`
  (`0x4F76B0`, called at `0x4443DC`) without testing the listener's team. The team comparison at
  `0x44441F` gates only the chat text. A message that the server relays to an enemy, such as a
  `TCLocalTeam` callout within 15 m or a `TCTeamAndLocalEnemies` message, is therefore heard by
  the enemy over his own team's radio, with no text. BF2142 does not play it (its client handler
  `0x0042e0c0`).
- **OpenBF2:** When the sender is a player of another team than the local player, the radio
  sample is not played. Nearby speech, the sender's own team and messages without a sender are
  unchanged.

### The local player hears his own voice without the radio

- **Retail:** In `Game::playbackRadioMessage` (`BF2.exe` `0x4441D0`) the local sender's radio filter
  is cleared, but his own message never takes the nearby-speech path and is played from the radio
  sample. The stock voice scripts point that sample at the radio-processed take and the nearby
  sample at the clean one (`VoiceMessages_PlayerTriggered.con`: `grunt/filter/...` and
  `grunt/No_filter/...`), so a player who calls for orders or a medic hears his own voice over the
  radio. BF2142 does the same (client handler `0x0042e0c0`).
- **OpenBF2:** A local sender hears his own nearby take, as a player beside him does, on foot and in any seat
  without a `soundFilter`: in a boat, a jeep, behind a mounted gun. Those beside him hear him that way, too. In a
  closed vehicle, or when there is no nearby take, the radio sample plays without a filter as before.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/Main/Game.cpp`

### Compiled effects follow the shaders and the video settings in use

- **Retail:** The renderer keeps compiled effects in
  `@HOME@/mods/bf2/cache/<adapter GUID>_3153_<filter quality>/<effect>.cfx` (`RendDX9.dll`
  `0x10034F60`, path from `0x10035054`), one directory for every mod but Special Forces. It uses a
  cached effect when the file is newer than the effect's source. The generated effects (`RaShader…`)
  have no source file, and a file in an archive has no date, so nearly every cached effect is used
  whatever it was compiled from:
  - a mod with its own shaders gets effects compiled from another mod's, and the other way round;
  - an updated shader archive has no effect until the player deletes the cache;
  - a change of the lighting quality or the antialiasing, which the effects are compiled for, keeps
    the old ones.
- **OpenBF2:** The cache is in `@HOME@/mods/<mod>/cache/OpenBF2_<key>/`, with a key over the adapter,
  the compiler flags, the generated defines (filter quality, lighting, antialiasing) and a version
  number for the code that generates and compiles effects. A cached effect starts with a hash of its
  source, of everything the source includes, and of its bytecode. One that does not match is compiled
  again, and so is one that D3DX refuses. Nothing is cached while debug defines are set. Retail's
  directory is neither read nor changed, so both clients can be used in turn.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/RendDX9/Ra/EffectSources.h`, `Code/BF2/RendDX9/Ra/EffectManager.cpp`,
  `Code/Tests/effect_sources.cpp`

### Grass is lit by the lights that reach it

- **Retail:** A cell of undergrowth asks for the lights around it (`RendDX9.dll` `0x1014A65B`..`0x1014A695`) with the field
  at `+0x18` of its box, the distance from the centre of the level to its farthest corner (stored at `0x101C65D4`), where
  the radius of the box is meant (`+0x1C`, `0x101C6669`). A few hundred metres from the centre, every light in view passes.
  Each muzzle flash, however far, traces a line through the world for every visible cell and is accepted whatever the line
  meets, then all the grass in view is drawn with a light that adds nothing to it.
- **OpenBF2:** The same lights are chosen, then a cell leaves out those whose range ends 4 m or more before it, farther than the
  blades reach. `gatherLights` traces no line for a light that is inside the sphere, where no hit can reject it. The picture is
  the same. On Daqing_Dawn (AIX) with 64 bots, both ways in turn every 32 frames of the same game (800x600, Ryzen 7 5800X3D,
  RTX 4070 Ti), a frame takes 0.32 ms less of processor time and 0.32 ms less of graphics card time with one such light in
  view, 0.58 and 0.61 ms less with two or more.
- **Applies to:** Client, all platforms.
- **Source:** `Code/BF2/Geom/UndergrowthSystemRender.cpp` (`keepLightsInReach`), `Code/BF2/Geom/XpLightManager.cpp`
  (`lm_gatherLights`).

### Turning in place follows the mouse

- **Retail:** A soldier who stands still first turns only the view, up to `soldier-lookMaxAngle`
  (40 degrees), then the body. At that limit one tick's input is used twice: it turns the body at
  once (`appliedYaw`, `BF2.exe` `0x5AE748`) and stays in the side look (`0x5AE7E8`-`0x5AE7F4`),
  which becomes the pending turn (`0x5AE805`) and is paid out again at `soldier-lookSideRestore`
  (4 degrees) per tick; `appliedYaw` is cleared only below the limit (`0x5AE839`). Linux ia-32
  server `081A9B05`-`081A9B7C`, `081A9088`-`081A90DB`. The view advances in steps, and one full
  turn of the mouse turns the view by 372 to 684 degrees, depending on its speed.
- **OpenBF2:** At the limit, an input beyond `soldier-lookSideRestore` turns the body at once and
  leaves the side look; a smaller one waits for the pending turn. The view turns by exactly the
  input. The formula is Ekiso's fix for Project Reality, from `emilekm/OpenBF2` commit
  `ded146293`.
- **Applies to:** Client; all platforms. Only the local player's own soldier, and only when this
  process decides its movement (a local or hosted game). Bots, other players and the prediction on
  somebody else's server keep the retail turn.
- **Retail clients:** A client connected to such a host receives the same yaw values in the same
  packets as before; only the angle the host's own soldier faces is different.
- **Source:** `Code/BF2/Game/Objects/Game/Soldier.cpp`

### The wait for the graphics card has a limit

- **Retail:** Each frame waits for the graphics card to finish an earlier one. The loop asks the
  event query until it stops answering `S_FALSE` (`RendDX9.dll` `0x100040F0`) and has no other way
  out. When the query never completes, which was seen as Windows woke a sleeping display, the game
  hangs for good.
- **OpenBF2:** After 20 ms the loop sleeps between two questions; after one second it gives up,
  writes the state of the device to `RendDX9Rebuilt.log`, and the frame goes on. The following waits
  last 50 ms at most until the card answers again.
- **Applies to:** Client and editor; Windows and the Direct3D 9 ports.
- **Source:** `Code/BF2/RendDX9/QueryManager.cpp`. The idea is from `AndreasLauvhjell/OpenBF2CE`,
  commit `729cc967`.

### A level's shadow settings end with the level

- **Retail:** `shadowManager.shadowMapDepthDistance` and `shadowManager.shadowMapSize` in a level's
  scripts write the light manager's fields (`RendDX9.dll` `0x1015C110`, `0x1015BFC0`), which get
  their defaults of 40 metres and 1024 texels only when the renderer starts (`0x100F4770`). A level
  that sets them leaves its values to every level played after it: after one that asks for 300
  metres, the next draws its shadows as far and as coarse.
- **OpenBF2:** The two values are remembered when a level's loading is announced, before its scripts
  run, and put back when it is unloaded. Values a mod sets outside its levels stay.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Geom/XpLightManager.cpp`, `Code/BF2/RendDX9/BF2Render.cpp`

### Client ricochets keep the same fraction as the server's

- **Retail:** `calculateCollisionType` writes a value `v`. The server hands `1 - v` to
  `GenericProjectile::ricochet` as the fraction that the round keeps (`bf2_w32ded.exe`
  `0x0056A8D8`..`0x0056A8F2`). The client hands on `v` itself (`BF2.exe` `0x004E22A2`..`0x004E22B3`),
  although the same function hands `1 - v` to `penetrate` (`0x004E2277`..`0x004E2295`). The fraction
  scales the damage and the rest of the lifetime, and a round that keeps less than a tenth of its
  damage does not bounce. So the client ends a round on hard ground, or shortly after, while that of
  the server bounces on and can still hit.
- **OpenBF2:** The client hands over `1 - v`.
- **Applies to:** Client; all platforms. Found by reading the images; no retail game reproduction.
- **Retail clients:** Nothing on the wire changes. The server still decides all damage.
- **Source:** `Code/BF2/Game/GameLogic/ClientGameLogic.cpp`

### List box rows are cut at 250 entries, and colour codes write past the row buffer

- **Retail:** The painter of a list box (`BF2.exe` `0x007C5C80`) copies each row into a fixed array of
  256 entries. A letter leaves at 250, so the rest of a longer row is not drawn. A colour code
  (section sign, `C` and four digits) goes on by six entries without a test, so a row with some forty
  of them writes past the array. The tooltip of a list has no test at all. `measureText`
  (`0x007C5280`) stops at 250 for an array that nothing reads, and a code that the end of the text
  cuts leads it past that end. Rows come from the chat and the kill messages, so other players write
  them.
- **OpenBF2:** The row keeps its first 256 entries on the stack and further ones on the heap, and only
  the width of the column ends a row. `measureText` needs no array, and a cut code leads to the end of
  the text.
- **Applies to:** Client; every list box (chat, kill messages, score board, menus). Found by reading
  the code; no retail game reproduction.
- **Retail clients:** Drawing only; nothing is sent.
- **Source:** `Code/BF2/Menu/ListBoxCharacterBuffer.h`, `BfNewListBoxNode.cpp`, `BfListBoxData.cpp`;
  `Code/Tests/list_box_row.cpp` (`bf2_list_box_row_check`)

### Loading a map does not hold the other players back

- **Retail:** A client shows the other players as they were a moment ago. It measures that delay: the
  time since the last measurement divided by the packets received, plus the depth of its action queue
  (`ClientConnection::handlePacketStatusNotification`, `BF2.exe` `0x005B2298`..`0x005B2348`). The first
  measurement starts when the connection is made (`0x005B28C8`), and nothing starts it anew after the map
  has loaded, during which hardly a packet comes. So the first delay grows with the time that the map
  took, until the next measurement. On one PC, with a map that took about a minute: 475 ms for 18
  seconds, then 128 to 179 ms.
- **OpenBF2:** Half a second without a packet is left out of the time. A change of map and a line that was
  cut are covered as well.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing on the wire changes; the client reports its delay as before.
- **Source:** `Code/BF2/Game/Common/ClientConnection.cpp`; `Code/Tests/connection_status_runtime.cpp`
  (`bf2_connection_status_check`, POSIX only)

## Server

### AI radio messages consume one allowance

- **Retail:** `GameServer::radioMessageFromPlayer` charges a bot at submission
  (BF2.exe `0x4C4FA8`, Windows dedicated `0x443270`, Linux ia-32 `0x080AD2F0`),
  then relays under that bot's own connection ID. `playerMessageEvent` charges it
  again (`0x4C8E9D`, `0x445F3D`, `0x080AEBE4`). One message therefore consumes two
  units of the configured allowance. The direct AI event path charges only at relay.
- **OpenBF2:** The from-player submission checks an AI sender's current blocked
  state without incrementing its count. The relay charges the accepted message once.
- **Applies to:** server-side AI radio submission, on every platform.
- **Retail clients:** Human accounting, radio event IDs, channels, payloads and
  wire formats are unchanged. An unmodified client receives the same radio messages;
  bots reach the configured allowance after the configured number of messages.
- **Source:** `Code/BF2/Game/GameServer/GameServer.cpp`.

### The dedicated server rejects ghost updates sent by a client

- **Retail:** `GhostManager::processReceivedPacket` is the same on the dedicated server as on the
  client (Linux ia-32 server `0x8098780`, `bf2_w32ded.exe` `0x557F20`): when a packet's ghost bit is
  set it stores the sender's tick, reads a control-object state and decodes up to 255 ghost records,
  which `readData` hands to `NetworkManager::setNetUpdate` and `disableObject`. A modified client
  can thus feed object state to the server. No reproduction is recorded.
- **OpenBF2:** In dedicated builds a set ghost bit makes `processReceivedPacket` fail before
  anything is decoded or applied, and the server disconnects that peer. The one-bit "no ghosts"
  block is accepted as before. Client builds, which also host local games, keep the retail body.
- **Applies to:** Server (dedicated builds); all platforms.
- **Retail clients:** A retail client never sets the ghost bit toward a remote server. In `BF2.exe`,
  `GhostManager::transmit` (`0x5BBB10`) writes it only with a control-object state or queued ghosts,
  and only `GameServer` and `ServerConnection` code supplies those (the callers of `0x5B7390` and
  `0x5BAE70`). The connection a joining client creates gets neither, so it always sends the one-bit
  empty block.
- **Source:** `Code/BF2/Game/Common/GhostManager.cpp`;
  [B2BF/OpenBF2 #1](https://github.com/B2BF/OpenBF2/issues/1)

### The server drops game events that a client may not send or that name entries outside its tables

- **Retail:** A connected peer may send any registered game event, and the receiver runs it
  (`ClientConnection::processReceivedPacket`). Seven server handlers emit Error, which ends the
  process (`~Debug`, `bf2_w32ded.exe` `0x439029`: `int3`, then a write to address 0):
  `KickBanEvent`, `BeginRoundEvent`, `EndOfRoundEvent`, `MissileInitEvent` and `RankEvent` on every
  receipt (`KickBanEvent::executeServer` `bf2_w32ded.exe` `0x53BA90`; Linux ia-32 server
  `EndOfRoundEvent` `0x8070BF0`, `MissileInitEvent` `0x80771C0`, `RankEvent` `0x80796A0`),
  `ArtilleryEvent` for any type but a fire request (`0x53D90B`, line 140) and `CommanderEvent` for
  an unknown action (`0x53B5BD`). Five readers index a table with a wire value: `ArtilleryEvent`
  the two artillery handlers with its team byte, `GrapplingHookUpdateEvent` a rope's particles and
  `GrapplingHookContainerUpdateEvent` its links with a segment byte (the first writes three
  fields there), and `PostRemoteEvent` the event manager's 12 handler lists with a four-bit
  category. `TargetDirectionEvent` uses the control-object and weapon interfaces of the object it
  names without a null test. Any client can therefore stop a server or make it read or write
  outside these tables ([B2BF/OpenBF2 #105](https://github.com/B2BF/OpenBF2/issues/105)). Not
  reproduced against a retail server.
- **OpenBF2:** These events are dropped: the five server-only events, an artillery event that is not
  a fire request or names a team other than 1 or 2, an unknown commander action, a rope segment past
  the end of the rope (or a container without a rope), a remote event category above 11, and a
  target direction for an object or weapon without the interface. Each site writes one stderr line
  at its first refusal. The connection stays open and nothing is sent back. Events that retail
  accepts run as before.
- **Applies to:** Server for the five server-only events, artillery, commander actions and target
  directions; client and server for the rope and remote-event readers, which both sides run. All
  platforms.
- **Retail clients:** A retail client never sends the five server-only events, an artillery event
  other than a fire request, or an unknown commander action, since the receiving retail server would
  stop. The other checks refuse only values outside tables that a retail sender fills from the same
  objects (rope segments, the 12 categories, teams 1 and 2, the vehicle it controls), so what a
  retail client sends or receives is unchanged.
- **Source:** `Code/BF2/Game/Common/ClientEventRefusal.h`, `Code/BF2/Game/Common/GameEvent.cpp`,
  `Code/BF2/Game/GameEvents/ArtilleryEvent.cpp`, `BeginRoundEvent.cpp`, `CommanderEvent.cpp`,
  `EndOfRoundEvent.cpp`, `GrapplingHookContainerUpdateEvent.cpp`, `GrapplingHookUpdateEvent.cpp`,
  `KickBanEvent.cpp`, `MissileInitEvent.cpp`, `RankEvent.cpp`, `TargetDirectionEvent.cpp`;
  [B2BF/OpenBF2 #105](https://github.com/B2BF/OpenBF2/issues/105)

### The Linux server keeps command-line arguments that contain spaces

- **Retail:** The Linux server's `main` joins `argv[1..]` with single spaces and no quoting (Linux
  ia-32 server `0x8052C70`). The option parser reads an unquoted value up to the next whitespace and
  a quoted one up to the closing quote (`SimpleParser::getKey`, `0x814A5F3`). A shell-quoted path
  with a space is therefore cut at the space; only an argument that itself contains the quotes
  works. Linux images only: the Windows server gets its line from `WinMain`.
- **OpenBF2:** The Linux entry point puts quotes around an argument before the join only where
  retail would cut it: the argument has text after whitespace, contains no option token (a `+`, a
  name, then whitespace or the end of the argument), and neither it nor an earlier argument
  contains a quote character. Under the same quote condition an empty or blank argument, unless it
  is the only one, is written as `""`: it parses as retail's empty value and survives the in-game
  restart of the macOS and Linux clients, which splits the stored line again. Every other argument,
  one whose whitespace is all at its end included, is joined unchanged, so every spelling that
  works on retail, such as an argument with its own quotes or one that holds several options,
  parses as retail's line; whitespace at the end of a value is cut as on retail. A value with
  whitespace is still cut as on retail when it contains an option token or follows an argument
  with a quote character. The restart can still change the parse where an argument holds a quote
  character, which the split reads as `CommandLineToArgvW` does, or where an argument that holds an
  option also holds the whitespace of an empty value, such as `+password  +port 1` passed as one
  argument. A value longer than 255 characters arrives whole, by the fix "Option values longer
  than 255 characters no longer overrun the parser's buffer".
  `bf2_command_line_join_check` compares the parse with retail's line through the recovered parser
  and, on macOS, the restart's round trip; not run on a server or client.
- **Applies to:** Server; Linux, and macOS, whose server uses the same entry point. The helper also
  serves entry points without a retail counterpart: the macOS and Linux clients and the rebuilt
  Windows console entry.
- **Retail clients:** The change is confined to how the server process reads its own command line.
  Nothing on the wire and nothing a client relies on changes.
- **Source:** `Code/BF2/Game/Main/BF2.cpp`, `Code/BF2/Game/Main/CommandLineJoin.h`,
  `Code/Tests/command_line_join_runtime.cpp`

### A spawner clears only an unparented wreck

- **Retail:** Before respawning, `ObjectSpawner::handleUpdate` destroys its last object when the
  armor found on that object or one of its parents is destroyed and the object is near the spawner
  (Linux ia-32 server `0x818E780`). A kit carried by a man-down soldier inherits the soldier's
  destroyed armor, so it is destroyed and parked in the object cache while still carried; the
  carrier's `dropKit` then attaches live items to it and the next cache pop aborts in
  `Object::enableCachedObject`. Seen on Project Reality's server, which keeps the retail body
  (emilekm). The Windows image was not read.
- **OpenBF2:** Only an object without a parent is cleared as a wreck; a carried object is left to
  its carrier.
- **Applies to:** Server, wherever a game is hosted; all platforms.
- **Retail clients:** Server-side object lifetime only; the carried kit is not destroyed, which is
  what a retail client already shows.
- **Source:** `Code/BF2/Game/Objects/Game/ObjectSpawner.cpp`; from emilekm/OpenBF2
  `fix/spawner-carried-kit`

### A soldier in a seat without its own collision part can be hit

- **Retail:** The projectile walkers test only the objects on the vehicle root's next-to-check chain,
  which is rebuilt after it has been marked dirty. A seat attaches its soldier with `Object::addChild`
  on the seat object, and `addChild` marks the chain dirty through that parent only, and only when the
  parent has response physics (Linux `bf2` ia32 `0x0830AA75` calling `0x08307870`; `bf2_w32ded.exe`
  `0x006DD3AC`, inlined). A seat object whose geometry part has no collision part has no response
  physics. Its soldier never joins the chain, and bullets pass through him with no skeleton test. Shipped
  examples: the DPV .50 cal seat (`JEEP_FAAV_rear_passenger`) and the Nanjing gunner
  (`JEP_nanjing_cupolabase`), both `geometryPart 2` with no collision part 2. It lasts until something
  else marks the chain dirty, for example any soldier leaving a seat. Reproduce on retail: put a player
  in the DPV .50 cal seat and shoot his head from 2 m.
- **OpenBF2:** After a seat attaches its occupant to a parent without response physics, the vehicle
  root's chain is marked dirty, so the next walk rebuilds it with the soldier.
- **Applies to:** Client and server, all platforms.
- **Retail clients:** Unaffected. The server decides hits and damage; a retail client only sees the
  gunner take the hits it already shows blood for.
- **Source:** `Code/BF2/Game/Objects/Game/PlayerControlObject.cpp` (`markSeatChainDirty`)

### A destroyed bridge closes the infantry navigation mesh

- **Retail:** An object with `ObjectTemplate.usedByAi 1` gets a destroyable part in every
  navigation map (`AIPathfinding::initializeDestroyableMapPart`, `AIDLL_w32ded.dll` `0x100A4DC0`).
  The part holds only the polygons that have a corner inside the object's box
  (`QuadTree::getPolygonsWithinBoundary`, `0x1016C1C0`, called from `0x1016DB40`). Destroying the
  object (ECAI event 17, posted by `ArmorGLComp`, `bf2_w32ded.exe` `0x63057C`) closes those
  polygons. Where the mesh crosses the object with a few large polygons, no corner is inside the
  box and the part is empty. On Wake Island the infantry mesh covers the 40 m wooden bridge with
  two triangles, so all six `wooden_bridge_segment` parts are empty on the Infantry map (the
  Vehicle map closes 55 to 110 polygons per segment): a destroyed segment closes nothing for
  infantry, and bots walk onto the missing deck and fall. Measured on the OpenBF2 dedicated
  server, which follows the same selection.
- **OpenBF2:** For an object that is initially walkable, the part also takes every polygon that
  overlaps the box's footprint, shrunk by a tenth of its size on each side, at a height inside
  the box, provided it has the material the part restores on repair: the material of retail's own
  selection, or, when that is empty, the material of the polygon that covers most of the
  footprint. Repair therefore never changes an added polygon's material, and the part's original
  material is unchanged. Neighbouring segments can share a polygon: restoring one part closes
  again the polygons of every walkable part that is still destroyed. Objects that are not
  initially walkable, and the double-precision selection, are unchanged.
- **Applies to:** Server: AI navigation, all platforms.
- **Retail clients:** The navigation mesh lives only in the server's AI. Nothing on the wire
  changes.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPathFinding/NavMesh/QuadTree.cpp`, `QuadTree.h`,
  `Code/Tests/aidll/destroyable_map_part_runtime.cpp`

### A ban by key is no ban of everybody

- **Retail:** `BanList::banPlayerKey` (ELF `0x80A3490`..`0x80A39F0`) takes the key hash that `gcd_getkeyhash` knows. A server that is not on the
  internet asks for no key, so that hash is empty, for this player and for all others: from then on `GameServer::challengeResponse` turns
  everybody away as banned. The shipped `admin/standard_admin/tk_punish.py` bans in this way (`admin.banPlayerKey <id> Round`), so one player
  who is punished for his team kills closes a local server until the end of the round.
- **OpenBF2:** What is no key is never banned as one. A player without a key is banned by his address, for the same time.
- **Applies to:** Server; all platforms.
- **Retail clients:** They are turned away with the same message as before, when they are banned.
- **Source:** `Code/BF2/Game/GameServer/BanList.cpp`, `Code/BF2/Core/ScriptText.h`; `Code/Tests/script_text.cpp`

## Client and server

### An animation is asked for the frames that it has

- **Retail:** An animation that does not loop is between frame 0 and frame 1 at its beginning, and between the last but one and the last at
  its end (ELF `0x0833949A` to `0x083394FA`, `0x083391E7` to `0x0833924A`). One of a single frame has no frame 1, and none before the first.
  One that loops is at frame -2147483648 when its time is no number, which a vehicle or soldier gets from a state that a server has sent
  wrong. `CompressedAnim::GetValue` looks for that frame behind or before the samples of the animation, block after block, until something
  there looks like it, or the memory ends. Battlefield 2 has no animation of a single frame; mods do, for soldiers who crouch or lie with a
  weapon: 35 in AIX_Extended, 133 in IDF, 360 in MVMOD, two in Forgotten Hope 2.
- **OpenBF2:** A frame before the first one is the first, one behind the last one is the last. All others are what they were.
- **Seen:** A server with IDF that ended in `CompressedAnim::GetQuat`, and a client that ended in `CompressedAnim::GetTrans`.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Animation/BoneAnimation/FramesInside.h`, `BoneAnimation.cpp`; `Code/Tests/animation_frames_inside.cpp`

### Unset rope awake time is zero

- **Retail:** `GrapplingHookRopeTemplate` leaves `awakeTime` unwritten at ELF `+0x1D0`
  (constructors `0x0817CBC0` / `0x0817CD20`) and Windows `+0x294` (`BF2.exe`
  `0x5D9AD0`, dedicated PE `0x578E10`). The ELF factory `0x085B5A80` calls scalar
  `operator new(0x1D4)` without clearing it; the dedicated factory `0x482800` likewise
  allocates `0x298` through the non-clearing memory allocator. Rope initialization
  reads it unconditionally (`0x08177F8F`) into its live awake interval. The hooked-rope
  timer compares against that interval (`0x08179F31`), so missing `ObjectTemplate.awakeTime`
  makes the sleep deadline depend on recycled heap bytes. Shipped content does set it:
  the base game creates no rope template, and Special Forces' `grapplinghookrope` in
  `common/DummyObjectsXpack.con` sets `ObjectTemplate.AwakeTime 6`.
  Not reproduced in retail.
- **OpenBF2:** Initializes the interval to zero. An unauthored hooked rope may sleep on
  its first positive timer step; an explicitly authored awake interval retains its behavior.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Changes no layout, packet, property or file format. An unauthored
  interval has no reliable retail value on which a player can depend; zero also matches
  fresh cleared pages. Existing authored rope intervals are unchanged.
- **Source:** `Code/BF2/Game/Objects/PerClassTemplateBodies.cpp`,
  `Code/BF2/Game/Objects/GrapplingHookRopeTemplate.h`, `Code/Tests/fx_sound_runtime.cpp`

### Unset replenishing ability drain is zero

- **Retail:** `ReplenishingAmmoCompTemplate` leaves its per-tick drain cache unwritten at
  ELF `+0x50` (constructors `0x0825B5A0` / `0x0825B600`) and Windows `+0x68`
  (`BF2.exe` `0x605A90`, dedicated PE `0x5A4AA0`). The factories use scalar allocation
  without clearing (ELF `0x085B6040`, client `0x507588`, dedicated `0x482C6B`). While
  the component has an owner and content sets an ability material, `updateComponent`
  reads the cache on every update (`0x0825A2D5`). It gates the server-only target loop
  (`isServer`, `0x0825A35A`); consumption follows only a successful heal or ammo
  replenish (`0x0825A5C3`). The setter `0x0825B790` writes the cache only when the drain
  is explicitly authored. Shipped content reaches the unwritten read: the base game's
  defibrillator sets `ammo.abilityMaterial 73` without `ammo.abilityDrain` or
  `ammo.abilityStrength`. Its strength cache is zero. With the shipped finite material
  modifiers, `GameLogic::heal` returns false at `0x080D7C47`, including during target
  acquisition (`0x0825B08A`). The target list therefore stays empty: opening or closing
  the loop gate changes no healing, projectile collection or ability consumption for
  this weapon. Its fired resurrection projectile is a separate path. Other content
  with nonzero strength can gate or consume ability using recycled heap bytes.
  Not reproduced in retail.
- **OpenBF2:** Initializes the cache to zero, giving an unauthored drain zero consumption.
  The authored drain and its division by 30 remain unchanged; the separate public
  drain field retains its retail `-1` default.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Changes no layout, packet, property or file format. It removes a
  heap-dependent drain with no reliable player-facing contract. The work loop is
  server-only; the shipped defibrillator's zero-strength target acquisition keeps that
  loop empty regardless of the cache. Authored drains retain their original behavior.
- **Source:** `Code/BF2/Game/Objects/Weapons/AmmoComponents/ReplenishingAmmoComp.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### New rotational bundles have no input owner

- **Retail:** `RotationalBundle` leaves its input-owner pointer unwritten (Linux ia-32
  constructors `0x081E9C50` / `0x081E9EA0`, member `+0x19C`; `BF2.exe` `0x66D130` and
  `bf2_w32ded.exe` `0x621D70`, member `+0x1B4`). Its factory uses scalar `operator new`
  (`0x081ECEC0`); the Windows allocation wrapper (`BF2.exe` `0x402CD0`) calls
  `Memory.dll::bf_malloc` (`0x10001F10`). That allocator either obtains a pool block
  (`0x10001D00`, `0x10001A10`) or calls CRT `malloc`; neither path clears the payload.
  The Linux factory imports libstdc++'s scalar new, which likewise does not promise cleared
  storage. `handlePlayerInput` compares the unwritten pointer with the player
  (`0x081EB56C`). Only a weapon using `GenericFireArm::setBlockRotBundleInput` writes it
  (`0x082520EF`); bundles without such a weapon can read recycled heap bytes. A stale
  pointer equal to the player suppresses that player's input. Not reproduced in retail.
- **OpenBF2:** Initializes the pointer to null, so a fresh bundle accepts player input until
  a weapon explicitly blocks it. Weapon-controlled blocking and unblocking keep their
  original behavior.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Removes an accidental input lock caused by heap reuse. It changes no
  object layout, packet, property, file format or authored input-blocking behavior. No player
  can reliably depend on the contents of an unrelated previous heap allocation.
- **Source:** `Code/BF2/Game/Objects/Game/RotationalBundle.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### Armor side-damage accumulators start at zero

- **Retail:** `ArmorGLComp` leaves two forward-side damage totals unwritten (ELF
  constructor `0x08217470`, `+0x22C/+0x230`; client `0x6891E0`, dedicated
  `0x632280`, `+0x244/+0x248`). The component's ordinary scalar allocation does
  not clear its payload. `damage` adds to the old values on hits whose local z is
  greater than 1, choosing the side by local x (ELF `0x0821837D` / `0x082183F6`,
  client `0x689887` / `0x689895`, dedicated `0x632707` / `0x632715`). These are
  not dead accumulators: when the root object has armor and the light template's
  projector-apply-mask flag is set, `LightSource::getProjectorMask` reads each total and
  enables its corresponding channel only below 10; NaN also masks it (ELF `0x082B1839` /
  `0x082B1856`, client `0x67DDBF` / `0x67DDEA`, dedicated `0x627D1F` /
  `0x627D4A`). Where that flag is enabled, heap bytes can start an undamaged
  vehicle with masked lights or prevent later damage from reaching the threshold.
  Shipped armored objects reach the accumulating read on damage. Whether shipped
  light content reaches the mask read is not established. The inspected data set
  comprises `Objects_server.zip` and `Objects_client.zip` from installed 1.50
  GameData's `mods/bf2` and `mods/xpack`, plus those two archives from `mods/xpack`
  in the Special Forces 1.50 client download. None of these six archives' `.con`
  or `.tweak` files contains a `projectorApplyMask` property. The ELF light-template
  constructor defaults it to false (`0x082B1DEB`); content outside those object
  archives was not inspected.
  Not reproduced in retail.
- **OpenBF2:** Initializes both totals to zero. The existing damage accumulation
  and projector threshold remain unchanged.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No layout, packet or content changes; these totals are not
  serialized. The ordinary remote-client damage path does not accumulate them:
  `ClientGameLogic::giveDamage` returns false without doing damage (ELF
  `0x080C4AA0`; client vtable `0x8AAD20`, slot `+0xE4`, body `0x4EC560`;
  dedicated image's client-logic body `0x465190`). On that path, a remote client's
  mask uses its initial totals, so zero keeps both damage-controlled channels
  enabled instead of taking their state from allocation bytes. A host executing
  server damage accumulates its own totals. This does not replicate server damage
  totals to remote clients or change the retail connection protocol.
- **Source:** `Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### New armor permits its first destroyed-state effect

- **Retail:** `ArmorGLComp` leaves its effect-suppression latch unwritten (ELF
  `+0x25C`, constructors `0x08217470` / `0x08217730`; Windows `+0x274`,
  client `0x6891E0`, dedicated `0x632280`). `init` (`0x08217F10`) attaches the
  owner and effect maps without writing it. On a client, `playEffect` can read it
  when `getEffect` selects a destroyed state, the effect differs from the current
  effect, and the global playback gate allows it (client `0x68812D..0x68814D`,
  latch read `0x688147`). The analogous ELF read at `0x0821A29A` is unreachable:
  `playEffectAllowed` (`0x082173E0`) returns false. Damage calls `_setHitPoints`
  directly; the public `setHitPoints` clears the latch only after `_setHitPoints`
  has already played effects
  (`0x08218080`). `reset` writes true in the ELF (`0x0821B860`) and dedicated PE
  (`0x632236`); no corresponding write was found in the client. Neither initialization
  nor the first damage transition requires a reset. Recycled bytes can suppress an object's
  first destruction effect. Dedicated images reject effect playback before the
  latch is read. Not reproduced in retail.
- **OpenBF2:** Initializes the latch to false. This constructor fix does not change
  the reset or hit-point setter bodies; the dedicated reset observation above does
  not establish client reset parity.
- **Applies to:** Client and server; all platforms; the effect gate reads it on clients.
- **Retail clients:** This is local effect state, absent from packets and content.
  Dedicated behavior, hit-point replication, layout and file formats are unchanged.
- **Source:** `Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### Fire components have a defined initial magazine count

- **Retail:** `FireComp` leaves the signed magazine-count cache unwritten (ELF
  `+0x34`, constructors `0x08262B90` / `0x08262DE0`; Windows `+0x3C`, client
  `0x621120`, dedicated `0x5C0510`). `setMaxShots(int, int)` writes its second
  argument there (`0x082626DF`; secondary-receiver client `0x6F3C0C`, dedicated
  `0x5A280C`). `GenericFireArm::handleUpdate` and `doFire` sample ammo and call
  that setter before `preUpdate`/`fire`, so the `ExplosivesFireComp::fire` reader
  (`0x08261438`) is dominated on those paths. The earlier alternate-fire vote is
  different: `GenericFireArm::requestFire` (`0x08250E80`) forwards to the fire
  component before `doFire`, without sampling ammo. In detonator mode,
  `ExplosivesFireComp::requestFire` adds the unwritten cache to the maximum-shot
  count to decide whether to switch back (`0x08261260`; secondary-receiver client
  `0x610AF6`, dedicated `0x5AFDD6`). In one `handleUpdate`, the input loop
  (`0x08250434..0x0825046C`) runs before the ammo sample and `setMaxShots`
  (`0x08250510..0x08250B18`). A client-side `SoldierNetworkable::setNetUpdate`
  restore (`0x08249FDE`) can set detonator mode without writing the cache, before
  the weapon is enabled. An alternate request in its first enabled update can then
  reach the read. The state-sync block inside `handleUpdate` runs after input and
  before sampling, so it cannot cause this first-read ordering. The ordinary mode
  toggle requires a planted charge and therefore a prior `doFire`, which samples first.
  Component attachment and `initComponent` do not supply the missing value.
  The fixture drives the component's restore/request decisions directly; it does
  not validate `GenericFireArm` input ordering or live network/input scheduling.
  Whether a retail client feeds the required first-update input after such a
  network restore has not been established or reproduced.
- **OpenBF2:** Initializes the cache to zero, matching cleared allocation bytes.
  An early request has no sampled magazines; subsequent `setMaxShots` calls supply
  the authoritative count and preserve both existing thresholds. The known signed
  word is modeled as an `int`; the remaining opaque bytes retain their extent.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No packet, property, layout or file-format changes. Normal
  firing overwrites the cache before use. The defined initial value removes heap
  dependence from the early alternate-fire decision; it does not alter sampled ammo.
- **Source:** `Code/BF2/Game/Objects/Weapons/FireComponents/FireComp.cpp`,
  `Code/BF2/Game/Objects/Weapons/FireComponents/ExplosivesFireComp.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### New armor has no pending hit-attribution timeout

- **Retail:** `ArmorGLComp` leaves the float timeout at `+0x3C` unwritten in all
  three images (ELF constructors `0x08217470` / `0x08217730`, client `0x6891E0`,
  dedicated `0x632280`). Attachment and `init` do not write it. An ordinary first
  `handleUpdate` subtracts delta time from it (ELF `0x0821AFB0`, client
  `0x68873E`, dedicated `0x6316EE`) even if no hit has occurred. Expiry clears the
  last-player weak reference and restores the can-team-kill flag; those already
  start null/true. `setLastHitCanTK` (`0x0821D8C0`) can independently clear that
  flag. If it does so before attribution writes a timer, a positive or NaN heap
  value can delay or prevent restoration; those setter callers have not been
  exhaustively classified. The inspected ELF damage caller pairs the flag setter
  (`GameLogicDamage::serverGiveDamage`, `0x080E14D5`) with an earlier
  `setLastHitPlayer` call (`0x080E147D`) on the same armor component. The latter
  still has its destroyed-state refusal, so this ordering alone does not prove
  every flag write supplies a timer. Other virtual setter sites and paths that
  enter the destroyed state before its first player-attribution call were not traced.
  The observable first-update effect remains
  unestablished. Later
  attribution supplies two seconds only when the `+0x15` gate is clear
  (`0x0821BA59..0x0821BAA9`); `updateStatus` supplies ten seconds only when
  template `+0x12A` is clear (`0x08219551..0x08219563`). Not reproduced in retail.
- **OpenBF2:** Starts the timeout at zero, removing the uninitialized float read.
  Later hit and destruction timers and expiry side effects retain their original behavior.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** A new component has no player attribution pending, but the
  independent can-team-kill setter's ordering remains unverified. No layout,
  packet, file format or authored timer changes; no stronger claim about that
  flag's early behavior is established.
- **Source:** `Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### First replication comparisons use defined records

- **Retail:** `PlayerControlObjectNetworkable::init` clears only each record's
  time and header byte (ELF `0x0823D770..0x0823D77D`, client
  `0x6356ED..0x635707`, dedicated `0x5E774D..0x5E7767`). With a camera seat,
  the first `updateStateMask` compares three live weapon indices with unwritten
  record-zero words at `+0x08/+0x0C/+0x10` (ELF `0x0823D88D`, `0x0823D8DE`,
  `0x0823D92C`) and the ducking byte at `+0x20` (`0x0823D96E`). The corresponding
  Windows update entries are client `0x635930`, dedicated `0x5E7990`.
  `TargetObjectNetworkable::init` clears positions and seeds record-zero activation,
  but skips player-id byte `+0x15` (ELF `0x0824CEC0`, client `0x639800`,
  dedicated `0x5EB8B0`). The first comparison reads that byte (ELF `0x0824D0A8`,
  client `0x6396F8`, dedicated `0x5EB7A8`). Neither array allocation clears the payload.

  `SimpleObjectNetworkable::UPDATE` sets its vectors and identity rotations but
  leaves the logical payload at `+0x98..+0xBB` unwritten (ELF `0x08245B70`, client
  `0x62EDC0`, dedicated `0x5E3180`). `reset` seeds transform and available physics
  and armor state, then clears replication state, but not the seat/parachute tail
  (ELF `0x082413D0`, client `0x62EE60`, dedicated `0x5E0CD0`). The first change mask
  compares the three weapon indices, ammo status and ducking on a seat, or the
  trigger message on a parachute (ELF `updateStateMask` `0x082417A0`, comparisons
  `0x08241B28..0x08241CB6` and `0x08241E1F..0x08241E26`). Those comparisons read
  allocation bytes in the initial record. The timing-probe word at `+8` likewise
  has no constructor store; only its
  guarded receive-side writer was found, so its new zero is deterministic storage
  without an established early consumer.

  `SpawnGroup::init` allocates four 16-byte records and seeds only record zero's
  team, active and has-points fields (ELF `0x081117A0`, client `0x656E30`, dedicated
  `0x60FEE0`). The first mask compares its unwritten AI-only byte, quantized X/Z
  bytes and squad word (`+5/+7/+8/+0xC`; ELF `0x08111A50`, client `0x657119..0x657187`,
  dedicated `0x6100D0`). The two `getPos` calls in init do not store the quantized pair.
  `ScoreManager::init` allocates 656 bytes without any payload stores (ELF
  `0x08107B30`, client `0x5C7800`, dedicated `0x566790`). Its first mask reads
  previous-record counters, tickets and winner/victory bytes before any snapshot
  has populated record zero (first counter comparison ELF `0x08107BC7`, client
  `0x5C7879`, dedicated update entry `0x5667C0`). Reset clears live team scores,
  not these records.

  `Player::init` seeds many fields but omits the alive byte (ELF record `+5`,
  `0x080EC8B0`; Windows record `+8`, client `0x4FB310`, dedicated `0x473370`).
  Its first comparison reads that byte (ELF `0x080ED566`, client `0x4FB969`,
  dedicated `0x4739C9`). Other omitted comparison fields include squad, camera
  flags, rank and the commander-status cluster. The player itself also leaves
  six commander-tool fields unwritten (ELF `+0xF8/+0xF9/+0xFA/+0xFC/+0x100/+0x104`,
  constructors `0x080E7FB0` / `0x080E89C0`; Windows `+0x114..+0x120`, client stores
  skip this range at `0x505879..0x50587F`, dedicated `0x47A709..0x47A70F`).
  `updateCommanderStatus` returns for
  non-commanders after clearing only UAV/scan readiness (ELF `0x080EA450`);
  `updateStateMask` still copies all six fields into the snapshot, without a
  commander test (ELF `0x080EE1CA..0x080EE35A`, client `0x4FC421..0x4FC5B3`,
  dedicated update entry `0x473970`). Received updates can supply them on a client;
  they do not supply a newly created server player's initial values.

  Thus the initial change masks depend on allocation bytes. Camera seats and commander
  targets have production creation/replication paths; which shipped templates
  enable every branch was not exhaustively classified. No retail runtime
  reproduction was performed.
- **OpenBF2:** Initializes the seat and target comparison fields to zero in all
  four records, the simple-object record's optional logical fields to zero after
  its recovered vector/rotation stores, and value-initializes the player,
  spawn-group and score histories.
  The six live player commander-tool fields start at zero too. These choices match
  cleared allocations. Existing init seeds and later snapshots replace those zeros
  in their original order. A non-commander now publishes unavailable tools and zero
  armor values instead of allocation bytes; a successful commander refresh still
  supplies the real values. Subsequent comparisons and wire encodings are unchanged.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No layout, protocol or file-format change. On the normal
  server path each transmitted field uses the refreshed current record.
  `Player::updateStateMask` copies the six commander-tool fields into that record
  for every player (ELF `0x080EE1CA..0x080EE35A`). Under bit `0x4000000`,
  `getNetUpdate` sends, among the group's fields, three one-bit flags (`0x080EF144`, `0x080EF193`,
  `0x080EF1E2`) and three armor values clamped to [0,1] in eight bits
  (`0x080EF235`, `0x080EF2C6`, `0x080EF357`). For a non-commander these now
  arrive as zero bits instead of allocation-derived values. Zero is a valid
  encoding that a retail server also sends whenever the player's storage happens
  to be clear. The client stores these fields (`setNetUpdate`,
  `0x080F22CF..0x080F2303`); no other receive-side effect was established.
  The seat ghost mask is full (`0x0823ED00`), as is the inherited mask for target,
  player, spawn-group and score state. Their initial change mask may differ by
  redundant fields. Simple objects' first weapon-index comparison sets change-mask
  bits 11/12/17 for the live -1 sentinels against zero. New ghosts request `0x5849B`
  (`0x08241770`), which excludes those bits. This is a valid existing field encoding,
  not a protocol extension. Sending before the first state refresh, including the
  negative-delta server branch, has not been established; such a read now gets cleared-memory
  values instead of heap bytes. Padding is not treated as gameplay state.
- **Source:** `Code/BF2/Game/Objects/Networkables/PlayerControlObjectNetworkable.cpp`,
  `Code/BF2/Game/Objects/Networkables/TargetObjectNetworkable.cpp`,
  `Code/BF2/Game/Objects/Networkables/SimpleObjectNetworkable.cpp`,
  `Code/BF2/Game/GameLogic/Player.cpp`,
  `Code/BF2/Game/GameLogic/SpawnSystem/SpawnGroup.cpp`,
  `Code/BF2/Game/GameLogic/ScoreSystem/ScoreManager.cpp`,
  `Code/Tests/fx_sound_runtime.cpp` (direct initialization, all four records, first
  and unchanged second masks, poisoned live player and record-array storage;
  no packets, heartbeat or world initialization),
  `Code/Tests/replication_defaults_controls.py` (temporary source copies omit each
  of the five record initializations; the fixture must reject each copy).

### Area trigger radius starts defined

- **Retail:** `AreaObjectTemplate` leaves its trigger radius unwritten (ELF
  `+0x188`, constructors `0x0816B200` / `0x0816B2B0`; Windows `+0x23C`,
  client `0x5FFC50`, dedicated `0x59C170`). Its base ends before this member;
  scalar allocation does not clear it. Only `setTriggerRadius` writes it
  (ELF `0x0816B447`, client `0x5FF4ED`). Adding a line point before that property
  uses allocation bytes to expand the bounds (`0x0816B3B3` / `0x0816B3F8`).
  `AreaObject::handleFrameUpdate` compares its square with the nearest segment
  distance (`0x0816AF78`), after the point-count and bounds tests. The script
  writer reads it too (`0x0816B681`). No `AreaObject` creation was found in the
  inspected base-game and Special Forces `Objects_server.zip` archives or the
  22 base-game level `server.zip` archives. Client content and loose scripts
  were not inspected; a shipped-content runtime trigger remains unestablished.
- **OpenBF2:** Starts the radius at 0.0f, matching cleared allocation bytes.
  Authored radii retain the existing absolute-value setter and bounds expansion.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No layout, packet or file-format change. Content that sets
  the radius before using it retains its behavior. Unset radii no longer inherit
  an unrelated allocation's value; those bytes have no reliable authored meaning.
- **Source:** `Code/BF2/Game/Objects/TemplateLeaves.cpp`,
  `Code/Tests/fx_sound_runtime.cpp` (poisoned construction, line insertion before
  the radius property, and later setter replacement; no world frame update).

### Control-point baseline capture state starts defined

- **Retail:** The constructors leave capture state unwritten (ELF `+0x16C`,
  `0x0816E5E0` / `0x0816E6F0`; Windows `+0x184`, client `0x5EAA10`, dedicated
  `0x58BD90`). The Windows secondary-interface getters read the word at receiver
  `+0x30` (`0x6CFB80` / `0x54A1B0`, interface at object `+0x154`). In the ELF,
  `ControlPoint::init` calls base init at `0x0816E8CF` before `addFlags` at
  `0x0816E916`. Base init invokes network-component initialization at
  `0x083088B7`; nonempty networkable info reaches `setNetworkableComp` at
  `0x0816E9AC`. `ControlPointNetworkable::init` calls `getCapturingState` at
  `0x0823123D` to seed its first baseline before `setFlag` can write the team at
  `0x0816F450`. Thus the initial baseline samples allocation bytes. This is an
  initialization read. The seed is the previous record in the first change-mask
  comparison (`0x082313C9..0x082313EC`); normal sends use the current record,
  refreshed from the object (`0x08231716`). The seed therefore affects only
  whether the first mask carries bit 0x40. No authored property is needed to enable
  replication: the template itself assigns `ControlPointInfo` (ELF
  `0x0816F91E..0x0816F93F`). Every inspected base-game level creates control points:
  545 create blocks in the 22 level `server.zip` archives. Windows has the same
  order: base init (`0x5EB1E3` / `0x58C383`) reaches network-component initialization
  (`0x5EAC80` / `0x58BF40`) and the baseline seed (`0x637D01` / `0x5E9DA1`)
  before `addFlags` (`0x5EB21A` / `0x58C3BA`). On clients, the constructor sets
  team -1 unless `unableToChangeTeam` is set (ELF `0x0816E698..0x0816E6AC`,
  client `0x5EAAC6..0x5EAAD4`). `setFlag(-1)` returns before writing capture state
  (ELF `0x0816F418`, client `0x5EB045`), leaving the member unwritten until a
  replicated update carries bit 0x40. The client HUD routine `0x464CF0` shows the
  takeover counter when this state is nonzero and differs from the compared team.
  Its tracked-point path was found; other interface readers and a retail runtime
  reproduction have not been established. Normal simulating server updates refresh
  state masks before connections (`0x080A89A5..0x080A89BF`,
  `0x080A8A23..0x080A8A3D`); whether a new ghost can be sent on the negative-delta
  path, which skips that refresh, remains unestablished.
- **OpenBF2:** Initializes capture state to zero, matching cleared allocation
  bytes and the existing neutral state. Later flag, capture and network updates
  retain their existing writes.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No layout, protocol or content-format changes. The existing
  signed capture-state field keeps its meaning. Normal packets carry the same
  current value; the first change mask may differ by a redundant bit 0x40, as with
  cleared memory. Before the first update, clients read neutral instead of heap
  bytes; the identified HUD reader could show a different counter only in that window.
- **Source:** `Code/BF2/Game/Objects/Game/ControlPoint.cpp`,
  `Code/Tests/fx_sound_runtime.cpp` (poisoned construction and direct production
  baseline initialization; no whole-world initialization or packet exchange).

### Inactive spawners compute their first spawn delay

- **Retail:** `ObjectSpawner` leaves its countdown unwritten when it starts inactive,
  or when construction has no server interface (ELF constructor `0x0818DAE0`,
  `+0x170`; client `0x5D1B10`, dedicated `0x571340`, `+0x18C`). The active-server
  branches either write -1 or calculate a delay (ELF `0x0818DDC1..0x0818DDED`,
  client `0x5D1CF8..0x5D1D1F`, dedicated `0x571528..0x57154F`).
  `setActive` reads the old countdown and skips calculation if it equals -1
  (ELF `0x0818F91F`; client `0x5CFDF3`, dedicated `0x56F933`, on the adjusted
  interface receiver). Thus an inactive spawner first activated with -1 in its
  allocation skips its fresh delay. The inspected base-game and Special Forces
  `Objects_server.zip` archives and 22 base-game level `server.zip` archives contain
  no `activeOnStart` command. No Special Forces level archives were inspected.
  Runtime activation does have an inspected console path: `Object.setActive`
  executor `0x085B7BE0` obtains the active object, checks its template class,
  then calls primary slot `+0x188` at `0x085B7C4E`. The `ObjectSpawner` primary
  table starts at `0x0889C108`; its word at `0x0889C290` is `setActive`
  (`0x0818F910`). This establishes the caller, but not an initially inactive
  shipped instance: the template defaults true, and no `activeOnStart` binding
  was found in the inspected ELF console-binding inventory. Loose scripts,
  other mounted archives, indirect template setters and the Python route remain
  unclassified. Shipped-content reachability of the unwritten countdown and a
  retail reproduction remain unestablished.
- **OpenBF2:** Initializes the countdown to zero before either constructor arm.
  First activation therefore takes the existing delay calculation. Active-server
  construction still replaces it with its original calculated delay or -1 sentinel.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Object layout, packet formats and content properties are unchanged.
  The change defines a previously allocation-dependent first activation; authored
  delays and subsequent countdown writes keep their existing semantics.
- **Source:** `Code/BF2/Game/Objects/Game/ObjectSpawner.cpp`,
  `Code/Tests/fx_sound_runtime.cpp` (poisoned-storage constructor check only;
  no server initialization, activation scheduling or spawning is exercised).

### Vehicle-drop controllers start with defined tracking state

- **Retail:** `DropVehicle` leaves its vehicle pointer and stationary timer
  unwritten (ELF constructors `0x08176940` / `0x081769F0`, `+0x13C/+0x164`;
  client `0x5E9EB0`, dedicated `0x58B310`, `+0x154/+0x17C`). Its previous-position
  vector starts at zero. `handleUpdate` reads the pointer first (ELF `0x08176B9B`,
  client `0x5E9F89`, dedicated `0x58B399`). Null removes the controller on that
  update (ELF `0x08176E80..0x08176E93`); a nonnull garbage pointer is dereferenced
  at `0x08176BA9`. The timer branch requires server mode
  and a controller not already landed (ELF `0x08176BE8..0x08176BFD`, client
  `0x5E9FE7..0x5EA003`, dedicated `0x58B3E1..0x58B3F7`), after the vehicle/armor
  checks. Movement squared below 0.01 adds delta time to the old timer; other movement
  clears it (ELF `0x08176CDD` / `0x08176DD7`, client `0x5EA09B` / `0x5EA0A9`,
  dedicated `0x58B495` / `0x58B4A3`). The first near-origin update can therefore
  use allocation bytes in the timer and its landing decision. The base-game
  `Weapons/common/RemoteControlledObjects/DropVehicle.con` defines this class;
  the inspected Special Forces `Objects_server.zip` defines no other one. Whether
  shipped vehicle drops first update within 0.1 m of the world origin is not
  established. The ordinary producer calls its landing-position search at
  `0x080C7B8D`; that search adds `getVehicleDropHeight` to the selected surface
  height at `0x080C8172..0x080C817B`. The base-game
  `Weapons/common/RemoteControlledObjects/DropVehicle.con` sets the drop height
  to 50. Surface-height bounds and movement before the
  first controller update were not followed, so that content value alone does
  not establish whether the near-origin timer branch runs. Both direct ELF
  creation paths call `setVehicle` after init
  (`CommanderToolState::dropVehicle`, `0x080C7CE6`, after init `0x080C7CDC`;
  `GameLogic::handleEvent`, `0x080D588B`, after init `0x080D5881`). Neither
  inspected caller invokes the controller's update between init and attachment.
  Generic console creation is a separate, inspected producer: `Object.create`
  executor `0x08802EE0` forwards to `ObjectTemplateAdm::createObject`
  (`0x0832A4D0`). It calls the selected template factory at `0x0832A557`, applies
  pose, sets flag `0x20000` and initializes the object (`0x0832A6DC` /
  `0x0832A6EA`), without calling `setVehicle`. The drop template's factory
  (`0x085B6F70`) allocates a controller and calls its constructor at `0x085B6F91`;
  that constructor enables tick updates at `0x081769D0`. The update-flag branch
  calls the manager's add-to-update slot at `0x0830A5B5`; the subsequent controller
  update's first pointer read has no intervening attachment on this producer path.
  This is a manually requested console path through the shipped template, not
  evidence that stock level scripts create unattached controllers. Python creation,
  level placement and inherited-init callback reentry remain unclassified.
  Neither corner was reproduced in retail.
- **OpenBF2:** Initializes the pointer to null and stationary time to zero,
  matching cleared allocation bytes. Normal drop producers still attach the
  vehicle before ticking; the generic console path now removes the unattached
  controller instead of dereferencing heap bytes. `setVehicle`, movement resets, timer
  accumulation and the landing threshold retain their existing behavior.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Object layout, packet formats and content properties are unchanged. The two
  inspected ELF creation paths still supply the vehicle (`0x080C7CE6`, `0x080D588B`).
  The near-origin timer starts with no
  stationary time, rather than time inherited from another allocation; no reliable
  authored behavior depends on those bytes.
- **Source:** `Code/BF2/Game/Objects/Game/DropVehicle.cpp`,
  `Code/Tests/fx_sound_runtime.cpp` (poisoned-storage constructor check only;
  no airborne update or landing is exercised).

### UAVs have a defined team before manager initialization

- **Retail:** `UAVVehicle` leaves its team and turn rate unwritten (ELF
  constructors `0x081CC8A0` / `0x081CC8E0`, `+0x144/+0x140`; Windows
  factories with inlined constructors `BF2.exe` `0x5C5CE0`, dedicated
  `0x565180`, `+0x15C/+0x158`). Scalar allocation does not clear the payload.
  The server manager writes team before publishing its active flag
  (`0x081CD455`) and turn rate before returning (`0x081CD551`); its normal
  update path therefore has both values. Destruction is a separate path:
  `destroy` reads the team without that active flag (ELF `0x081CC9D9`,
  client `0x5C608D` / `0x5C6139`, dedicated `0x564C4D`) to select remote
  recipients and the local HUD notification. An object created through the
  general factory can be destroyed without manager initialization. Remote
  clients also create the object through that factory; the game-logic UAV
  creation notification uses its supplied team for the nametag, without
  writing the vehicle's team (`0x4F14BB..0x4F14F3`). Every remote-client destruction
  therefore reads the unwritten team; the local HUD notification (`0x5C6139`)
  fires when those bytes equal the local player's team. The base game's
  `Vehicles/Air/uav_pred/uav_pred.con` creates a `UAVVehicle`; the inspected
  Special Forces `Objects_server.zip` adds no other definition. Thus shipped
  content instantiates this class, including on remote clients; template loading
  does not initialize these instance fields. The destruction notification path
  has not been reproduced in a retail session.
- **OpenBF2:** Starts the team at zero and turn rate at zero. Manager initialization
  still supplies the authoritative team and flight rate before managed updates.
  Team filtering before that initialization uses defined storage instead of heap bytes.
  Turn rate is deterministic storage: no reachable read before the manager's
  write was found, so it is not part of this retail fix.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Managed server flights and their team payloads are unchanged.
  No layout, packet, property or file format changes. Unmanaged destruction loses
  accidental recipients selected by unrelated allocation contents.
- **Source:** `Code/BF2/Game/Objects/Game/UAVVehicle.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### New recoil history starts at zero

- **Retail:** `SoldierBasedRecoilComp` leaves all ten shot-history words at
  `+0x60..+0x87` unwritten (ELF constructors `0x0827CAD0` / `0x0827CB40`,
  client `0x608F80`, dedicated `0x5A81A0`). Neither its base constructor nor
  component attachment, initialization, reset or disable fills the history.
  Its scalar factory allocation is not cleared. `postFire` writes only the
  next ring slot (ELF `0x0827D3E7`), while an update carrying flag 4 scans every
  entry (`0x0827CC75`, client `0x609127`, dedicated `0x5A8357`) whenever
  recoil is enabled. It can read nine or ten unwritten entries before ten
  shots have occurred, even without any rollback. A heap word equal to the
  current tick can spuriously recalculate the recoil sample. The recoil getter
  also walks history (`0x0827D275`, client `0x6091B5`, dedicated `0x5A83E5`).
  The read-only base-game template scan finds 52 tweak files setting
  `ObjectTemplate.recoil.hasRecoilForce 1`, and the inspected Special Forces
  `Objects_server.zip` contains five such files, including `sasrif_g36k.tweak`. Shipped
  content therefore enables the read; no property initializes instance history.
  Not reproduced in retail.
- **OpenBF2:** Initializes all ten words to zero, matching cleared storage.
  Actual shots still replace one entry at a time. The existing tick-zero,
  ring-wrap and adjacent-word alias behavior is retained; zero is a defined
  initial value, not a new invalid-history sentinel.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Changes no layout, packet, property, authored recoil graph
  or random-sampling rule. It removes dependence on unrelated heap bytes from
  the local prediction history; authoritative shot ticks retain their original behavior.
- **Source:** `Code/BF2/Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.cpp`,
  `Code/Tests/fx_sound_runtime.cpp`

### Collision checks skip unopened report files

- **Retail:** `CollisionCheck.checkStaticCollisionMeshes` constructs a default `io::File`
  without opening it, then writes each checked mesh report and a final summary. The writes
  are unguarded at Linux ia-32 `0x0858236D` / `0x0858250F`, dedicated PE
  `0x00480A61` / `0x00480B72`, and `BF2.exe` `0x00536D55` / `0x00536E00`.
  `File::write` dereferences the null stream (ELF `0x08435982`, dedicated PE
  `0x00660345` / `0x00660356`, client `0x006ACF05` / `0x006ACF16`), so even
  an empty map crashes when the summary is written.
- **OpenBF2:** Skips each write while the file is not open. The command still runs its
  collision checks, formats its diagnostics and submits its lines and labels. A console
  diagnostic must not take the program down. Missing LODs are handled by the adjacent fix.
- **Applies to:** Client and server; all platforms containing the command.
- **Retail clients:** Only this local diagnostic's unopened-file writes differ. Network
  messages, collision simulation, content formats and client/server session behavior do
  not change; unmodified retail clients and servers are unaffected.
- **Source:** `Code/BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp`;
  fixture `Code/Tests/console_collision_check_runtime.h`.

### Collision checks skip missing LODs

- **Retail:** `CollisionCheck.checkStaticCollisionMeshes` stops when a mesh lacks the
  requested LOD, before writing its report: Linux ia-32 branches at `0x085820E4`
  to `abort` at `0x08582BFE`; the dedicated PE executes `INT3` at `0x004806D2`
  and the client PE at `0x00536AD6`.
- **OpenBF2:** Skips that mesh and checks the next object. The existing report stream
  retains `Checking collision mesh <name> on lodlevel <lod>`, then adds
  `Skipping collision mesh: requested LOD is not available.` The reason distinguishes
  an unavailable LOD from a malformed mesh. The active console receives that report;
  an open report file receives it too. Retail's per-object stream has no visible file
  output while the file remains unopened. No faces or vertices of the missing LOD are read.
- **Applies to:** Rebuilt BF2 client and dedicated engine images on every platform
  containing the command (retail references: BF2.exe, bf2_w32ded.exe and Linux ia-32 bf2).
- **Retail clients:** This local diagnostic changes no collision simulation, network
  messages, content formats or session behavior. Unmodified retail clients are unaffected.
- **Source:** `Code/BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp`;
  `Code/Tests/console_collision_check_runtime.h` visits a missing LOD before a valid mesh,
  checks the console text and verifies that the command returns.

### Particle template reads refuse absent descriptors

- **Retail:** Particle templates start with a null renderer descriptor at `+0x3C`
  (`ParticleSystemTemplateBase` constructors, ELF `0x0820DF10` / `0x0820E000`).
  Emitter initialization (`0x0820D3D0..0x0820D4F1`) creates it only when the
  `ParticleSystemManager` singleton exists. Sprite (`0x082125D0`), Mesh (`0x08203BC0`),
  Trail (`0x08214050`) and NSA (`0x08204F70`) use the same conditional creation, so
  they also retain null descriptors on a dedicated server without that factory.
  Reading `ObjectTemplate.timeToLive` then crashes: getter `0x0820F750` loads
  `+0x3C` and dereferences it at `0x0820F75C`. The complete
  [getter inventory](tracks/bf2/particle-template-reads.csv) records 105 unguarded
  descriptor reads: 42 base, 12 sprite-base, 15 Sprite, 4 Mesh, 13 Trail, 14 NSA and
  5 Emitter getters. It also records the seven descriptor getters with retail guards.
  The Windows getter bodies have not been inspected; the crash evidence above is ELF-only.
- **OpenBF2:** The common console binding read entry refuses these unavailable reads
  with exactly `Method is not active!`, the console's existing inactive-binding answer.
  No getter result is invented. Binding-scoped read policies leave setters, unrelated
  template properties, local emitter/view fields and the seven already guarded getters
  unchanged. Every read with an existing descriptor still calls its original getter.
  Every zero-argument execution also performs a `std::map` lookup. An Fx property read
  first calls `getType`, `getObjectName`, `compareIgnoreCase` and `activeParticleBase`
  (up to five virtual calls); these queries have no side effects.
  This guard covers text commands and direct/binary binding execution; direct C++ getters
  and descriptor-dependent script saving retain their caller preconditions.
- **Applies to:** Rebuilt BF2 client and dedicated engine images on every platform
  (BF2.exe, bf2_w32ded.exe and native bf2). A client with a descriptor retains
  its retail read behavior; a client missing its renderer receives the same refusal.
- **Retail clients:** Only local authoring-console reads without renderer resources differ.
  Setters, content loading, descriptor layout, file formats, network messages and gameplay
  behavior are unchanged; unmodified retail clients are unaffected.
- **Source:** `Code/BF2/Core/ConsoleObjectBase.cpp`,
  `Code/BF2/Game/Objects/Fx/ModuleWorldObjTemplFx.cpp`,
  `Code/BF2/Game/Objects/Fx/ParticleSystemTemplates.h`;
  `Code/Tests/console_bindings_runtime.cpp` checks absent-descriptor reads on all five
  leaf types and normal descriptor-backed client reads through the real bindings.

### Windows computer names keep all 15 characters

- **Retail:** `GetComputerNameA` receives capacity 15 (`BF2.exe` `0x004C4717`,
  `0x004C471E`; `bf2_w32ded.exe` `0x004428D0`, capacity store `0x004428EF`). A
  15-character computer name needs 16 bytes including its terminator, so the call fails
  and the cached name becomes `"unknown"` (`BF2.exe` `0x004C4728`–`0x004C4740`).
  With no configured server name, `getServerName` produces `"BF2 server on unknown"`
  (`bf2_w32ded.exe` `0x0054D250`). `SwiffHost::getComputerName` also exposes the cached name.
- **OpenBF2:** Passes the full 255-byte buffer capacity, preserving all 15 characters.
  Query failures still cache `"unknown"`.
- **Applies to:** Client and server; Windows.
- **Retail clients:** The default server-name text contains the actual computer name;
  configured server names, protocol fields, file formats and gameplay behavior are unchanged.
  Retail clients already accept the same text from an explicitly configured server name.
- **Source:** `Code/BF2/Core/SystemInfo.cpp`, `Code/BF2/Game/Utility/BuildNrUtil.cpp`,
  `Code/BF2/Menu/SwiffHost.cpp`

### Distributed lightmap jobs start numbering at zero

- **Retail:** `DistributedLightRenderer`'s constructors leave the job counter at `+0x08`
  unwritten (`BF2.exe` `0x46C350`; Linux ia-32 server `0x080C15A0`, `0x080C1C20`). Its first
  read is in `addObjectToJobQueue` (`BF2.exe` `0x46C20A`; Linux `0x080C2946`): the old value
  becomes the queued work item's id, then the counter advances. The first lightmap job therefore
  gets whatever number the heap held. Not reproduced in a retail lightmap farm.
- **OpenBF2:** Initializes the counter to 0, so jobs are numbered from 0 for each new renderer.
- **Applies to:** Client and server lightmap-farm code in client builds; all platforms. The
  rebuilt dedicated image excludes this implementation; no constructor was identified in
  `bf2_w32ded.exe`.
- **Retail clients:** The counter is internal queue bookkeeping. `assignWorkItem` (`BF2.exe`
  `0x46BA30`; Linux `0x080C3460`) sends the object id or terrain-patch index in data block 4,
  not this job id. The block's format and contents are unchanged.
- **Source:** `Code/BF2/Game/DistributedLightRenderer/DistributedLightRenderer.cpp`

### The material manager's unwritten word starts at zero

- **Retail:** `MaterialManager`'s constructors leave the word at `+0x10` unwritten (Linux ia-32
  server `0x0810E480`, `0x0810E540`). No read of that word was identified in the image's
  `MaterialManager` methods, so no first consumer or gameplay failure is established. The Windows
  layout differs: `BF2.exe` `0x63C340` and `bf2_w32ded.exe` `0x5ED190` initialize a map count at
  `+0x10` (`0x63C379`, `0x5ED1C9`); no corresponding independent scalar was identified there.
- **OpenBF2:** Initializes the retained `m_unknown10` member to 0 instead of leaving its value
  indeterminate. Its purpose remains unknown, and no observable behavior change is established.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No code in the rebuilt tree reads this member. Material selection, collision
  properties, saved material data and network messages are unchanged.
- **Source:** `Code/BF2/Physics/MaterialManager.cpp`

### The spawn manager's unwritten words start at zero

- **Retail:** `SpawnManager`'s constructors leave the words at `+0x14` and `+0x24` unwritten
  (Linux ia-32 server `0x081124F0`, `0x081126B0`). No reads of either word were identified in
  the image's `SpawnManager` methods, so no first consumers or gameplay failures are established.
  The Windows constructors (`BF2.exe` `0x6599A0`; `bf2_w32ded.exe` `0x611EE0`) use a different
  container layout: the spawn-group map starts at `+0x14`, the mapped-id map at `+0x24`, and the
  group-id counter at `+0x20` starts at 1. No corresponding independent scalars were identified.
- **OpenBF2:** Initializes the retained `m_unknown14` and `m_unknown24` members to 0 instead of
  leaving their values indeterminate. Their purposes remain unknown, and no observable behavior
  change is established. The separate group-id counter still starts at 1.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No code in the rebuilt tree reads these members. Spawn-group allocation,
  selection and replication are unchanged, including the group ids sent to retail clients.
- **Source:** `Code/BF2/Game/GameLogic/SpawnSystem/SpawnManager.cpp`

### The post-remote event's unwritten word starts at zero

- **Retail:** A `PostRemoteEvent` is 0x54 bytes on 32-bit images. The event maker allocates that
  size (Linux ia-32 server `0x0805F320`; `bf2_w32ded.exe` `0x4363D0`; `BF2.exe` `0x441100`), and
  so do the constructor call sites that were checked in those three images. The Linux amd-64
  maker allocates 0x58 (`0x415EC0`). The maker clears the float at `+0x4C` (`+0x50` on amd-64).
  Neither it nor a constructor of the three 32-bit images writes the following word, and no read
  of that word was identified in the class's methods. `serialize` passes the float to
  `BitStream::writeBits` (Linux ia-32 server `0x08077B50`; `bf2_w32ded.exe` `0x53A020`;
  `BF2.exe` `0x53CD20`; amd-64 `0x42C450`), which reads one byte past a 32-bit source when the
  destination is not byte aligned (Linux ia-32 server `0x08431280`; `bf2_w32ded.exe` `0x661440`;
  `BF2.exe` `0x6B6550`; amd-64 `0x79E7B0`). Retail therefore reads one indeterminate byte of that
  word. The byte only reaches bits behind the field, which `writeBits` restores. No retail
  failure is known.
- **OpenBF2:** Declares the word as `m_unknown50` and initializes it to 0. Its purpose remains
  unknown. This also corrects a reconstruction error: the rebuilt 32-bit class ended at 0x50
  bytes, so the same read left the object, and a Windows x86 dedicated server crashed when the
  object ended at an inaccessible page. The 64-bit size stays 0x58.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** The word is not serialized. The bits written for the event are the same as
  before, so nothing a retail client sends, receives or relies on changes. Not run against a
  retail client.
- **Source:** `Code/BF2/Game/Common/GameEvent.h`, `Code/BF2/Game/Common/GameEvent.cpp`

### Option values longer than 255 characters no longer overrun the parser's buffer

- **Retail:** `SimpleParser::getKey` copies an option's value with `strncpy` into a 256-byte stack
  buffer with no bound and writes the terminator after the copy, in the unquoted and the quoted arm
  (Linux ia-32 server `0x814A4F0`: buffer at `ebp-0x128`, copies at `0x814A62B` and `0x814A6D0`;
  `BF2.exe` `0x45CB80`: copies at `0x45CD4F` and `0x45CCCF`; `bf2_w32ded.exe` `0x43FB70`: copies
  at `0x43FD6A` and `0x43FCDD`). A value longer than 255 characters writes past the buffer into the
  rest of the frame: in the Linux image and `BF2.exe` into later locals, saved registers and the
  return address; in `bf2_w32ded.exe` first into the stack cookie, which the function compares
  before it returns (`0x75663F`; the mismatch path was not read). The parser reads the process
  command line (`BF2Engine::parseParameters`, Linux ia-32 server `0x8131EC0`, `BF2.exe`
  `0x409CA0`) and, in `BF2.exe`, the text of menu event 5 (`0x40BE55`), which the menu sends and
  writes to `CommandLine.cmd` (`0x493B90`). Not reproduced on retail.
- **OpenBF2:** `getKey` takes the value from the string itself, without the buffer. As on retail it
  ends at the first NUL, so values of up to 255 characters give retail's result; longer values
  arrive whole. The option search, the quoted arm's search for the closing quote and the failure
  path that keeps the found option id are unchanged. `bf2_command_line_join_check` compares the
  function with a model of the retail body for values of up to 255 characters and checks values of
  256, 1000 and 4096 characters in both arms; not run in a server or client.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Only the process's own reading of its command line, and of the client's
  menu-supplied command line, changes. Nothing on the wire changes.
- **Source:** `Code/BF2/Game/Utility/SimpleParser.cpp`, `Code/Tests/command_line_join_runtime.cpp`

### Player actions received before the connection has a player are dropped (BF2NULL)

- **Retail:** `PlayerActionManager::processRcvdPlayerActions` dereferences its player pointer after
  testing only the count (`bf2_w32ded.exe` `0x616F9F`; Linux ia-32 server `0x809D9BD`), although its
  caller tests the same pointer for null just before (Linux ia-32 server `0x809DAF1`). A client that
  sends an action block while its connection has no player crashes the server: the BF2NULL advisory
  ([B2BF/OpenBF2 #27](https://github.com/B2BF/OpenBF2/issues/27)). The crash was not reproduced.
- **OpenBF2:** With no player bound the received actions are dropped: the function returns false,
  which its caller ignores, and the input high-water mark does not move.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing on the wire changes: the action block is read from the packet exactly
  as before, and no disconnect follows. The fix acts only where a retail server crashes, and a
  retail client sends no action block while it has no player, so no working session depends on the
  old behavior.
- **Source:** `Code/BF2/Game/Common/PlayerActionManager.cpp`;
  [B2BF/OpenBF2 #27](https://github.com/B2BF/OpenBF2/issues/27)

### Data-block announcements above 1 MiB are refused

- **Retail:** `DataBlockManager::newDataBlock` allocates the 32-bit length a peer announces after
  testing only that no block is in progress (Linux ia-32 server `0x808C7E0`, `new[]` at `0x808C837`;
  the same in `BF2.exe` `0x679C30` and `bf2_w32ded.exe` `0x617B80`). `DataBlockEvent::deSerialize`
  (Linux ia-32 server `0x806F9F0`) reads that length with no range check, so any connected peer can
  make the receiver, a server included, try to allocate up to 4 GB.
- **OpenBF2:** `newDataBlock` refuses a length above `0x100000` the way it refuses while a block is
  in progress: nothing is allocated, the block's chunks are then dropped by `addDataChunk`, and the
  connection stays open. The first refusal is logged once per process.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** The cap applies only to blocks a peer announces to the receiver. A retail
  client sends the server two kinds, its client-info record and remote-console text, both far below
  1 MiB, and what the server sends is unchanged. The senders are read from the recovered client
  source; not measured in a joined session.
- **Source:** `Code/BF2/Game/Common/DataBlockManager.cpp`,
  `Code/BF2/Game/Common/DataBlockManager.h`, `Code/Tests/datablock_cap_runtime.cpp`;
  [#30](https://github.com/kr4uzi/OpenBF2/issues/30)

### Game event readers keep wire lengths and counts inside their buffers

- **Retail:** Seven `deSerialize` functions trust a wire length or count (addresses in the Linux
  ia-32 server): `PostRemoteEvent` `0x8077A70` reads up to 255 bytes into 52; `ChangeSquadNameEvent`
  `0x806B500` and `ChallengeEvent` `0x806A870` up to 255 into 32 and 16, then write a NUL;
  `StringBlockEvent` `0x807D530` and `DataBlockEvent` `0x806F9F0` up to 255 into 63;
  `PythonCommandEvent` `0x8078270` up to 15 values into 4; `ChangePlayerNameEvent` `0x806B0A0`
  forces no terminator. `BF2.exe` does the same.
- **OpenBF2:** Each reader stores at most what its buffer holds, skips the excess bits so that later
  events stay aligned, and terminates the names. Events within the sizes are read exactly as before,
  and the wire format is unchanged.
- **Applies to:** Client and server; all platforms. Whichever side receives an event runs its
  reader.
- **Retail clients:** The readers differ only for events that carry more than the buffers hold. The
  retail constructors cap what is sent: squad and player names at 31 characters plus a terminator,
  chunks at 63 bytes, four command values (read in `BF2.exe` and the Linux server). The
  `PostRemoteEvent` constructors have no cap, but a payload above 52 bytes would overwrite the
  sender's own count byte. A retail client therefore never sends such an event, and what it receives
  is unchanged. Not run against a retail client.
- **Source:** `Code/BF2/Game/Common/GameEvent.cpp`,
  `Code/BF2/Game/GameEvents/ChangeSquadNameEvent.cpp`,
  `Code/BF2/Game/GameEvents/StringBlockEvent.cpp`,
  `Code/BF2/Game/GameEvents/ChangePlayerNameEvent.cpp`,
  `Code/BF2/Game/GameEvents/ChallengeEvent.cpp`, `Code/BF2/Game/GameEvents/DataBlockEvent.cpp`,
  `Code/BF2/Game/GameEvents/PythonCommandEvent.cpp`

### The server refuses a kit the player's team does not have

- **Retail:** `GameServer::handleNetworkEvent` masks a client's kit request to 0..15 (Linux ia-32
  server `0x80AC894`), and `ServerGameLogic::selectKitAndUnlockLevel` (`0x80FBDA0`) stores it
  unchecked; stock levels register kits 0 to 6 per team. At the next spawn
  `ServerGameLogic::spawnPlayer` finds no kit for the team and index and raises the Error "TBM:
  Unable to create the requested kit!" (`0x8100370`); an emitted Error ends the process. Not
  reproduced. `bf2_w32ded.exe` stores the kit with no check as well (`selectKitAndUnlockLevel`
  `0x4543E0`, the vtable slot after `selectTeam` as in the Linux image); its request masking and
  `spawnPlayer` were not read.
- **OpenBF2:** `selectKitAndUnlockLevel` stores nothing and returns false unless the player's team
  is 0 to 2 and the kit is registered for that team, in the same kit map `spawnPlayer` reads; the
  previous kit and unlock level stay. Accepted requests are stored as in retail.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** Nothing on the wire changes. An unmodified client sends only kits its HUD
  offers for its team, 0 to 6 on both teams in 1.50, and the server checks them against the team it
  already holds, so they are accepted as before. Only a kit the player's team lacks, which takes a
  modified client or a mod whose teams have different kit lists, is refused where retail would end
  the process at the next spawn.
- **Source:** `Code/BF2/Game/GameLogic/ServerGameLogic.cpp`; from [B2BF/OpenBF2
  #9](https://github.com/B2BF/OpenBF2/issues/9)

### The server gives no weapon that the player has not unlocked

- **Retail:** A client asks for a kit and an unlock level in one number. `ServerGameLogic::selectKitAndUnlockLevel` stores both
  as they come: `bf2_w32ded.exe` `0x4543E0` calls the player's `setKit` (`+0x168`), `getTeam` (`+0xE4`) and
  `setChosenUnlockLevel` (`+0x24C`) and nothing else; `Player::isUnlocked`, the next slot (`+0x250`), is not asked. The kit that
  the player spawns with takes that level (`Kit::handlePickup`). Only the HUD of the client looks at what the player has
  unlocked (`BF2.exe` `0x7A20B0`), so a modified client spawns with every weapon. Read in the code, not tried against a retail
  server.
- **OpenBF2:** The server asks `Player::isUnlocked` itself. A level that the player does not have is stored as 0, the standard
  weapon of the kit; the kit is taken as asked.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** Nothing on the wire changes. The unlocks of a player come from the server (`UnlockEvent`), and an
  unmodified client offers only levels for which the same test of the same unlocks succeeds. A server that
  unlocks everything (`ServerGameLogic::setUnlockAll`) gives level 99 to all, as before.
- **Source:** `Code/BF2/Game/GameLogic/ServerGameLogic.cpp`

### A squad spawn without room nearby is at the leader's height

- **Retail:** A spawn on a squad leader looks for a free place around him, up to five times. The
  search starts at his feet, his height less 0.875 m (`SpawnPoint::getSpawnPosition`,
  `bf2_w32ded.exe` `0x58107A`). When all five fail, it returns false with that lowered position
  still in its result (`0x58121B` to `0x58122F`), and `ServerGameLogic::spawnPlayer` spawns the
  soldier there whatever it returns. A soldier's own position lies that far above his feet, so he
  appears with his feet 0.875 m below the leader's: in the thickness of a floor or a terrace, where
  he hangs or falls through to the storey below. Seen with bots; not reproduced on a retail server.
- **OpenBF2:** Without a free place the soldier appears where the leader stands, at the leader's
  height. A spawn that finds a place is unchanged.
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing on the wire changes, only the height the server chooses for that spawn.
- **Source:** `Code/BF2/Game/Objects/SpawnPoint.cpp`

### The server refuses a team outside 0 to 2

- **Retail:** `GameServer::handleNetworkEvent` passes the 32-bit team a client requests (Linux ia-32
  server `0x80AC7F8`) to `ServerGameLogic::selectTeam` (`0x80FBC40`; `bf2_w32ded.exe` `0x455900`),
  and `Player::setTeam` (`0x80F3410`) stores any value. The player update sends the team as team + 1
  in 0 to 3; for any other team the writer raises the Error "(fatal error) Value out of bounds"
  (IO/BitStream.inl, line 59; `Player::getNetUpdate` `0x80EEA74`, `0x80F02AA`). Team -1 passes the
  update, but a spawn attempt, such as one with the spawn screen's reset group -1, asks
  `ScoreManager::getTeamScore` (`0x8107890`) for it, which raises the Error "TBM: Incorrect team
  number" for every team but 1 and 2. An emitted Error ends the process. Not reproduced. The
  Windows server's update writer was not read.
- **OpenBF2:** `selectTeam` returns false for a team below 0 or above 2 before anything changes: no
  team change, no Python notification, no correction event. Teams 0 to 2, team 0 included, are
  handled as in retail.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** Nothing on the wire changes. A retail client requests a team only through
  `HudKitSelection::selectTeam` (`BF2.exe` `0x7A2180`), which sends neither -1 nor the current
  team, and the stock spawn screen asks for teams 1 and 2 (`spawnManager.setPlayerTeam 1` and `2`
  in `HudElementsSpawn.con`). Another value takes a modified client or that console command typed
  with it. Every refused value makes a retail server raise one of the Errors above at the next
  player update or spawn attempt; the Error ends the process only when it is emitted
  (`Debug::~Debug`, Linux ia-32 server `0x83C0580`, aborts only on the paths that emit the
  message), and whether a retail server's default filter state emits these Errors was not checked.
  Whether a player can enter that command in the retail console was not checked.
- **Source:** `Code/BF2/Game/GameLogic/ServerGameLogic.cpp`,
  `Code/Tests/gamelogic_registries_runtime.cpp`

### The server refuses a squad request for another team

- **Retail:** `JoinSquadEvent::executeServer` passes the team byte from the packet to
  `SquadManager::addToSquad` (Linux ia-32 server `0x8075270`), and `addToSquad` (`0x811CC20`)
  looks the squad up in that team without comparing it with the player's team.
  `ChangeSquadNameEvent::executeServer` (`0x806B7A0`) likewise renames the packet's team's squad
  and has `setSquadName` add the named player to it. A request for the other team's squad thus
  puts the player into that squad's member set, while `Squad::addToSquad` (`0x81198F0`) sets only
  the player's squad number, so the clients show the player in the same-numbered squad of their own
  team, and makes them its leader when that squad has no players.
  `SetSquadLeaderEvent::executeServer` (`BF2.exe` `0x53E890`, `bf2_w32ded.exe` `0x53BBB0`) makes the
  sender leader of the packet's team's squad when that squad has no leader, also without comparing
  the teams.
  The player is later removed from their own team's squad, where `removeFromSquad` (`0x811CF50`)
  does not find them and returns, so the other team's squad keeps a member who is not in it, even
  after that player leaves the server.
  `setSquadName` refuses a squad with members, and the round reset keeps members, so that squad can
  no longer be created until the server restarts, and the client offers the same squad, the lowest
  one without players, every time. This is a candidate cause of "cannot create squads after (some)
  round changes" ([B2BF/OpenBF2 #37](https://github.com/B2BF/OpenBF2/issues/37)): a client sends
  its own team as it knows it, which is stale while a team change, such as an autobalance move, has
  not reached it yet. Not reproduced on retail.
- **OpenBF2:** The three handlers ignore the request when the player it would add or promote exists
  and is on a different team than the packet names. Requests for the player's own team are handled as in
  retail.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** Nothing on the wire changes. An unmodified client names its own team
  (`HudSquad::joinSquad`, `BF2HudManager::createSquad`), so its requests are handled as before.
  Only a request made with a stale or foreign team is dropped; the client then stays outside the
  squad, as after any refused join, and can ask again.
- **Source:** `Code/BF2/Game/GameEvents/JoinSquadEvent.cpp`,
  `Code/BF2/Game/GameEvents/ChangeSquadNameEvent.cpp`,
  `Code/BF2/Game/GameEvents/SetSquadLeaderEvent.cpp`

### The server posts only the remote events that a client sends

- **Retail:** `PostRemoteEvent::executeServer` (`bf2_w32ded.exe` `0x53A180`) posts whatever event the
  packet names into the server's event manager. Most of these events are the server's own.
- **OpenBF2:** From a client the server takes the ten connection events that a client sends (loaded,
  database received, reset, spawn group, team, kit, giving up, and three of a light map node) and a
  squad leader's answer to a player who wants to join (HUD 18 and 19), none of them delayed. Others
  are dropped, with one stderr line the first time.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** These are all the remote events that an unmodified client sends (`GameClient`,
  `ClientGameLogic`, `DistributedLightRenderer`, `HudQuestionManager`).
- **Source:** `Code/BF2/Game/Common/ClientEventRefusal.h`, `Code/BF2/Game/Common/GameEvent.cpp`;
  `Code/Tests/client_events.cpp`

### The server checks who asks for a squad change

- **Retail:** Six handlers trust what the client writes. `LeaveSquadEvent` (`bf2_w32ded.exe`
  `0x53AEA0`) lets the leader of any squad, and a connection without a player, remove anybody from
  any squad of either team. `SetSquadLeaderEvent` (`0x53BBB0`) makes any player of either team the
  leader of a squad without one, and refuses the member to whom the server itself offers a bot's
  squad (HUD 36), since the bot still leads it. `ChangeSquadNameEvent` (`0x53C450`) puts the player
  whom the packet names into the new squad, and so takes him out of his own, whoever sent it.
  `InviteEvent` (`0x53D0D0`) lets anybody withdraw anybody's invitation. `CommanderEvent`
  (`0x53B400`) takes the team from the packet when a player applies, accepts or declines: a client
  gets the command of the other team, with its orders and its assets, or declines for the player who
  was asked. `RequestEvent` (`0x5406E0`) has the AI repeat its order for any squad of either team.
  Read in the image, not tried against a retail server.
- **OpenBF2:** A player leaves by himself or is removed by the leader of that squad. A member takes
  the lead when nobody has it or a bot does. A squad is created by the player who will be in it. An
  invitation is withdrawn by the leader, or declined by the player who got it. A player applies for
  the command of his own team, and only the one who was asked accepts or declines. The AI repeats an
  order for the leader of the squad or for the commander. Other requests are ignored.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** Nothing on the wire changes. An unmodified client sends each of these requests
  for its own player, team and squad (`BF2HudManager::createSquad` and `leaveSquad`,
  `HudSquad::applyInviteList`, `HudQuestionManager`), so they are handled as before. The one that
  retail refuses by mistake, taking over a bot's squad after the server's own question, now works as
  it does in a local game.
- **Source:** `Code/BF2/Game/GameEvents/SquadRights.h`, `SquadRights.cpp`, `SquadEvents.cpp`,
  `LeaveSquadEvent.cpp`, `SetSquadLeaderEvent.cpp`, `ChangeSquadNameEvent.cpp`, `InviteEvent.cpp`,
  `CommanderEvent.cpp`, `RequestEvent.cpp`; `Code/Tests/squad_rights.cpp`

### Squad orders outside the game's tables are dropped

- **Retail:** `IssueSquadOrderEvent` carries the number of the order as a byte, which the server
  passes on unchecked (`bf2_w32ded.exe` `0x53CD60`). For a request, `Squad::issueRequest`
  (`0x45D730`) uses it, without a bound, as the index into two arrays of four. The client has no mark
  for a leader's order on a place unless its number is 4 to 9, and ends the game (`OrderMarker`, "No
  valid orderMarker for ordertype", `BF2.exe` `0x5E6E43`). Read in the images, not tried against a
  retail server.
- **OpenBF2:** Client and server drop a request above 3, a leader's order below 4, and any order above
  9, or above 10 when it names an object (10 is a control point, which has no mark on the ground).
  Each side writes one stderr line at its first refusal.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** An unmodified client sends requests 0 to 3 (`BF2HudManager::sendRequest`) and
  orders 4 to 9 (`sendOrder`), and the bots give orders 4 to 6. None of them is refused.
- **Source:** `Code/BF2/Game/GameEvents/SquadRights.cpp`, `IssueSquadOrderEvent.cpp`;
  `Code/Tests/squad_rights.cpp`

### The server limits how often a client asks for squad changes

- **Retail:** `ClientConnection::processReceivedPacket` runs every event that it receives. An order, a
  request, an invitation or a new squad is sent on to a squad, a team or everybody, with the messages
  and sounds that go with it. Chat and radio messages have a limit, these have none, so one client can
  flood the others.
- **OpenBF2:** The ten squad and commander events of a client are counted together: 80 at once, and 10
  a second after that. The rest is dropped, with one stderr line the first time. Bots and the player
  who hosts the game do not send events over the network and are not counted.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** The most that an unmodified client sends at once is one event for each player it
  invites, 63 in a team of 64.
- **Source:** `Code/BF2/Game/Common/ClientConnection.cpp`,
  `Code/BF2/Game/GameEvents/SquadEvents.cpp`, `SquadRights.cpp`; `Code/Tests/squad_rights.cpp`

### Squad orders go to their own team only

- **Retail:** `SquadManager` sends the orders of a leader and of the commander, the requests and the
  answers to every client (`bf2_w32ded.exe` `0x45E3E4`, `0x45E5A7`, `0x45E799`, `0x45E305`). A client
  shows those of its own team, but a modified one reads where the other team attacks and what it asks
  its commander for.
- **OpenBF2:** They go to the players of the team, and to a demo that is being recorded. A client no
  longer knows the orders of the team that it changes to, so the server sends the orders of a squad to
  a player who joins it, and those of every squad to a new commander. An order that is gone is sent as
  declined, which removes it.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** The events and their format stay the same, and only the messages of the other
  team, which a client never shows, are missing. A player who joins a squad also sees an order that was
  given before he connected; on a retail server he sees only later ones.
- **Source:** `Code/BF2/Game/GameLogic/SquadManager/SquadManager.cpp`,
  `Code/BF2/Game/GameEvents/SquadEvents.cpp`, `JoinSquadEvent.cpp`, `CommanderEvent.cpp`;
  `Code/Tests/squad_events.cpp`

### A client posts only the remote events that a server sends

- **Retail:** `PostRemoteEvent::executeClient` (`BF2.exe` `0x53CDF0`) posts whatever event the packet
  names into the client's event manager, with the packet's bytes as its data. The game posts some of
  these events to itself only, and their handlers expect data of the game's own. Not reproduced against
  a retail client.
- **OpenBF2:** From a server the client takes the connection events 3, 4, 5, 6, 9, 10 and 20, the
  game-logic events up to 24 but for the commander's requests (17, 18 and 21), and the HUD events up to
  83 but for those that the game posts to itself (5, 7, 38, 73 and 79 to 81), none of them delayed. Others
  are dropped, with one stderr line the first time. The text of HUD event 51, what a revived player
  hears, ends within its 32 bytes.
- **Applies to:** Client; all platforms.
- **Retail servers:** The list holds every `PostRemoteEvent` that `bf2_w32ded.exe` builds (74 places), and
  all that a script names with `sendGameEvent` (up to 24) and `sendHudEvent` (up to 78), but for those
  left out.
- **Source:** `Code/BF2/Game/Common/ClientEventRefusal.h`, `Code/BF2/Game/Common/GameEvent.cpp`;
  `Code/Tests/client_events.cpp`

### Only the squad leader is told that a member left

- **Retail:** When a player leaves a squad, `Squad::removeFromSquad` sends HUD event 21 to every
  member, the leaver included (Linux ia-32 server `0x8119D00`). The client's handler shows
  "#PLAYERNAME# has left your squad" to any receiver on the same team who is in a squad, except the
  leaver (`BF2.exe` `0x75B0FE`..`0x75B176`), so every remaining member gets it although only the
  squad leader needs it ([B2BF/OpenBF2 #80](https://github.com/B2BF/OpenBF2/issues/80)); BF2142
  tells only the leader.
- **OpenBF2:** The server sends event 21 only to the leaver and the squad leader. The client shows
  the text only when the local player is a squad leader, so it also behaves this way on a retail
  server. When the leader leaves, nobody else gets event 21; the members then get the new-leader
  event (HUD 24) as before. The kick event (HUD 20) still goes to every member.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Event 21 does nothing else on a member's client: `BF2HudManager` is its only
  receiver, and for another player it only adds the chat line (squad lists are built from the
  players' own squad fields). The leaver, whose client closes its squad view on its own id, and the
  leader still receive it. A retail client on an OpenBF2 server therefore loses only the extra
  message.
- **Source:** `Code/BF2/Game/GameLogic/SquadManager/Squad.cpp`,
  `Code/BF2/Menu/BF2HudManagerHudEvents.cpp`, `Code/Tests/hud_hud_event_runtime.cpp`

### Player names keep up to 27 characters

- **Retail:** The server builds a joining player's name as clan tag, a space and the nick, and
  `GameServer::createPlayerWithValidName` keeps only its first 23 characters (Linux ia-32 server
  `0x80AFCA0`, constant `0x17`); `GameServer::changePlayerName` does the same (`0x80B3460`). The
  client caps the tag at six characters (`GlobalSettings::getNamePrefix`, `BF2.exe` `0x4B0A00`) and
  a GameSpy unique nick has up to 20 (`GP_UNIQUENICK_LEN` 21), so a full name has up to 27
  characters and long names lose their end in the game, the scoreboard and server queries
  ([B2BF/OpenBF2 #59](https://github.com/B2BF/OpenBF2/issues/59)).
- **OpenBF2:** Both functions keep up to 27 characters. With a name collision the retry suffix
  `_<id>` (at most `_255`) still fits in the 31 characters the player events carry.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** The wire format is unchanged: `CreatePlayerEvent` carries the name in a
  32-byte field (31 characters and a terminator, Linux ia-32 server `CreatePlayerEvent` serialize
  and deSerialize) and `ChangePlayerNameEvent` up to 31, so names of 24 to 27 characters arrive
  whole. On the receiving side the recovered client code keeps player names in `std::string`
  (player, scoreboard, squad list, kill and chat messages, nametags, whose format buffer has 4096
  bytes), the end-of-round reader uses a 256-byte buffer, and the PunkBuster client copies at most
  32 bytes into a 33-byte field; no fixed buffer smaller than 28 bytes holds a player name. A
  longer name can be drawn wider in the scoreboard and nametags; that was not checked in a retail
  client.
- **Source:** `Code/BF2/Game/GameServer/GameServer.cpp`

### A question of the HUD that runs out while another takes its place

- **Retail:** `HudQuestionManager::update` (`BF2.exe` `0x789020`), `replyCategory` (`0x789240`) and `removeMatchingQuestions` (`0x7890E0`) go through a list of
  questions with an iterator while the answer to one of them changes that list. `addQuestion` (`0x7892F0`) gives the list back with its memory
  (`clearCategory`, `0x788490`) before it puts the new question in. The post of the commander does that: the time to answer runs out, the player declines, and he
  is asked once more. The loop then reads memory that is no longer the list.
- **OpenBF2:** the three loops read a copy, and leave out a question that has gone meanwhile (`HudQuestionWalk.h`). What is asked, and what is answered, is the same.
- **Applies to:** the client
- **Retail clients:** not concerned. The crash was seen with OpenBF2 on 24 December 2026: 0xC0000005 in `HudQuestionManager::update`.
- **Source:** `Code/BF2/Menu/HudQuestionManager.cpp`, `Code/Tests/hud_question_walk.cpp`

### A way point to an unknown area does not end the game

- **Retail:** `AIStrategicObjectManager::addWayPoint` reports a name that no strategic area has with Error (Debug type 6), then returns without a way point.
  One such line ships with the original game: `Levels/Dalian_plant/server.zip`, `GameModes/gpm_cq/16/ai/StrategicAreas.ai`, line 54, asks for
  `CPNAME_DP_SP16_powerplant`, a name of the single player layout, in the conquest one. Whoever loads bots there loses the game while it loads.
- **OpenBF2:** the same words go to the log (Debug type 8), and that way point is left out. The two other errors of the function are as they were.
- **Applies to:** the bots of a match on this computer and of a dedicated server
- **Retail clients:** not concerned. `+loadLevel Dalian_plant +maxPlayers 16` with bots ended there before.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicObjectManager.cpp`

### A vehicle that is not whole does not end the game

- **Retail:** two checks of a vehicle's templates report with Error (Debug type 6) and end the game: `NetworkManager::analyseObject`, line 706, a seat without
  `ObjectTemplate.setNetworkableInfo`, and `PlayerControlObject::enter`, line 771, a seat without `ObjectTemplate.aiTemplate` that someone enters while bots are in the match.
  After the first one the seats that follow would take the plan of their neighbour, and after the second one the player would be left half in the vehicle.
- **OpenBF2:** both are written once per template as Error, through `reportContentError`, and the match goes on. The seat that the network does not know has a plan
  with nothing in it, so nothing of it is sent. A bot does not get into a vehicle that is not made for bots. A player does, and the bots are not told, neither then nor when he leaves.
- **Applies to:** the client and the server, all platforms
- **Retail clients:** no message changes. Seen with a jeep of a mod whose `.tweak` names other templates than its `.con`.
- **Source:** `Code/BF2/IO/Network/NetworkManager.cpp`, `Code/BF2/Game/Objects/Game/PlayerControlObject.cpp`

### No bot has a player id below zero

- **Retail:** `BotManager::getBotFromPlayerId` looks the id up in an array without a look at the id. A target that no player drives any more, an empty vehicle or a soldier who has
  just died, answers -1, and the four bytes in front of the array are read. As long as they are not -1 as well, the answer is the bot of that number, or a read out of the list of bots.
- **OpenBF2:** no bot for an id below zero or above the array.
- **Applies to:** the bots of a match on this computer and of a dedicated server
- **Retail clients:** not concerned. AddressSanitizer reported it 18 times in three minutes with 63 bots, from `BBFire::chooseWeapon`, `BBFire3d::calculateUrgency`,
  `BBPFireInfantery::createPlanInternal` and `BAPIWFire::~BAPIWFire`.
- **Source:** `Code/BF2/AI/AIDLL/AI/Main/BotManager.cpp`

### Content errors are logged without ending the game

- **Retail:** Four content checks emit Error (Debug type 6), which ends the process when
  enabled: `BundleTemplate::addBundleChilds` reports a missing child other than an optional
  `S_` sound on a non-dedicated client (`BF2.exe` `0x62892C`–`0x6289DA`);
  `KitTemplate::addBundleChilds` reports any missing child (`BF2.exe` `0x594A10`,
  `bf2_w32ded.exe` `0x55CA70`, Linux ia-32 server `0x8185CE0`);
  the client `EventManager::postEvent` overloads and node `postEventNextUpdate` report
  "Attempted use of unregistred event" for an unregistered category/ID, subject to their
  existing exemptions (`BF2.exe` `0x68DB0E`, `0x68DCCB`, `0x68DE0B`); and
  `SoldierTemplate::makeScript` reports "SoldierTemplate doesn't have makeScript implemented.
  Save failed..." (`BF2.exe` `0x5F4870`, Linux ia-32 server `0x81B8C60`). The control flow
  following these diagnostics already skips the missing child, dispatches or queues the event,
  or returns false without writing a save. Termination prevents those failure paths from
  completing. No retail game reproduction was run.
- **OpenBF2:** These checks write their original text as Error through the normal typed log
  and console sinks without invoking fatal diagnostic handling. Before the console exists,
  the message goes to stderr. Repeats are suppressed for the process lifetime: one message
  per parent/missing-child pair at each template site, per event category/ID across the three
  event checks, and per soldier template name. The existing runtime dedicated guards,
  optional-sound exemption, event exemptions, child IDs, dispatch order and failed-save
  result remain. Other Error diagnostics and all frontiers keep their termination policy.
- **Applies to:** Client on all platforms for the bundle and event checks; client and server
  on all platforms for kit children and soldier saves. No platform-specific selection.
- **Retail clients:** Only local content diagnostics change. Valid children, event payloads,
  registrations, packet formats and save formats are unchanged. A host skips an unavailable
  kit child as the existing failure path specifies, and a refused soldier save still returns
  false with no output. No client message or protocol transition changes.
- **Source:** `Code/BF2/Core/ContentError.h`, `Code/BF2/Core/EventManager.cpp`,
  `Code/BF2/Game/Objects/Base/BundleTemplate.cpp`,
  `Code/BF2/Game/Objects/Game/KitTemplate.cpp`,
  `Code/BF2/Game/Objects/Game/SoldierTemplate.cpp`,
  `Code/Tests/content_errors_runtime.cpp`, `Code/Tests/content_errors_runtime.py`.

### Wrong-length voice challenge datagram is dropped instead of ending the server

- **Retail:** `VoipServerConnection::HandlePacketChallengeString` (Linux ia-32 server `0x8127600`,
  `bf2_w32ded.exe` `0x54AEA0`) answers any length other than 10 with the Error diagnostic
  "BFVoipChallengeString packet length is invalid", and an emitted Error ends the process
  (`Debug::~Debug`, Linux ia-32 server `0x83C0580`). The voice channel is a bound UDP socket read
  from any sender, so one datagram whose last byte is 104 can end the server. Not reproduced on a
  retail server.
- **OpenBF2:** A length other than 10 returns silently, without a log line, since a line per
  malformed datagram would itself flood the log. A 10-byte challenge is handled as in retail.
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** The challenge travels between the voice server and the game server, not to or
  from game clients, and a 10-byte challenge takes the retail path. Only a malformed datagram is
  treated differently: it is ignored.
- **Source:** `Code/BF2/Game/GameServer/VoipServerConnection.cpp`

### The server prints the internet-backend failure text instead of a pointer

- **Retail:** When the matchmaking services cannot be initialized, `GameServer::init` builds the
  text "FATAL ERROR: Your server cannot communicate with the required internet backends..." in an
  `ostringstream` and then streams the stream object itself into both diagnostics through
  `operator<<(const void*)` (Linux ia-32 server `0x80A72E1`, `0x80A73A3`; `bf2_w32ded.exe`
  `0x44AEF3`, `0x44AF74`; `BF2.exe` `0x4CFB03`, `0x4CFB84`). The server operator sees a pointer
  value instead of the text.
- **OpenBF2:** Both diagnostics carry the text itself (`message.str()`).
- **Applies to:** Client and server, wherever a game is hosted; all platforms.
- **Retail clients:** Only console and log text of the hosting process changes. Nothing is sent to
  clients.
- **Source:** `Code/BF2/Game/GameServer/GameServer.cpp`

### FireComp::requestFire tolerates a firearm without a player

- **Retail:** When the weapon template names an ignored fire button, `FireComp::requestFire` calls
  `getCurrentFiringButton` on the firearm's player without a null test (Linux ia-32 server
  `0x82630C0`, dereference at `0x82630F2`; `BF2.exe` `0x6202A0`, dereference at `0x6202C0`), so a
  firearm without a player crashes there. With no ignored button the player is never read. When a
  firearm has no player in play was not established.
- **OpenBF2:** A null player skips only the ignored-button comparison. The rest of the function runs
  as in retail, on the path retail takes when no button is ignored.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing a client sends or receives changes. With a player the function is
  retail's; without one the server keeps running where retail crashes.
- **Source:** `Code/BF2/Game/Objects/Weapons/FireComponents/FireComp.cpp`;
  [#30](https://github.com/kr4uzi/OpenBF2/issues/30)

### AIPlayer::getPlayerControlObjectId tests the vehicle for null before using it

- **Retail:** `AIPlayer::getPlayerControlObjectId` fetches the player's vehicle and reads the
  vehicle's template before any null test. The Linux image tests the pointer only afterwards,
  answering -1 (Linux ia-32 server `0x83FC6C8`, test at `0x83FC6D3`); the Windows images have no
  test at all (`bf2_w32ded.exe` `0x752F7B`, `BF2.exe` `0x82625B`). A player without a vehicle
  therefore faults. Whether a bot's player can be without a vehicle when this runs was not
  established.
- **OpenBF2:** Tests the vehicle first and answers -1 for null, the answer the Linux image's late
  test names; otherwise identical.
- **Applies to:** Client and server, wherever bots run; all platforms.
- **Retail clients:** AI-interface code inside the hosting process. No message changes; where retail
  would fault, the host carries on.
- **Source:** `Code/BF2/AI/AIInterface/BFKnowledge/AIPlayer.cpp`

### SAI::releaseUnitFromObject skips the second free at the end of the set

- **Retail:** After `BotInfo::removeAssigned` has erased the unit and advanced the set iterator,
  `SAI::releaseUnitFromObject` reads the iterator's value again and calls `free` on that bot without
  an end test (Linux ia-32 `libaidll.so` `0x32D6D0`: reload at `0x32D733`, call at `0x32D74F`). When
  the released unit was the last one, the value comes from the set's header node and is used as a
  bot index. Whether the Windows AI libraries do the same is not known.
- **OpenBF2:** Calls `free` only when the iterator is not at the end of the set. Retail's quirk of
  freeing the next assigned unit, not the released one, is kept.
- **Applies to:** Client and server, wherever bots run; all platforms.
- **Retail clients:** The change is bot strategy bookkeeping inside the hosting process; no protocol
  data changes.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIStrategic/SAI.cpp`

### A bot who repairs or resupplies a fixed weapon goes to that weapon

- **Retail:** For a weapon that cannot move, `BBPMedicAssist::createPlan` sends the bot to the entry position, the spot
  bots also board it from. It asks the bot's own unit for that spot, not the weapon's (Linux ia-32 `libaidll.so`
  `0x2952B1`; `AIDLL_w32ded.dll` `0x100FFDFE` takes the bot's information at `[ebp-0Ch]`, the target's is at
  `[ebp-18h]`). A soldier never has one: `AIObjectUnit::init` finds it for objects that cannot move and leaves the
  constructor's zeros otherwise. So the engineer or support soldier heads for 0/0/0, the middle of the map, or stands
  where he is when no way leads there, for as long as the weapon stays damaged or short of ammunition. Measured on a map
  with many fixed weapons: five minutes of bots' time in a game of ten, one of them standing for 527 s on end.
  Beside the weapon he may still hold the wrench for minutes without effect: it works on what a ray from his eyes hits
  within its radius, and the legs of a machine gun's bipod are too thin for that. The engine then asks the AI what the
  bot repairs, but `AIPlayerCourier::getRepairTarget` (`libaidll.so` `0x3B2F20`, `AIDLL_w32ded.dll` `0x100BF140`) only
  knows parts of bridges.
- **OpenBF2:** Asks the weapon's unit, and takes the weapon's own place when that spot is farther from it than the tool
  reaches (it is looked for up to 13 m behind the weapon). `getRepairTarget` names the weapon the bot repairs when
  neither it nor what it is a seat of can move, and the part of a bridge otherwise. For vehicles nothing changes.
- **Applies to:** Servers and local games, wherever bots run; all platforms.
- **Retail clients:** Bot decisions inside the hosting process. No message, protocol or file format changes.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotBehaviourPattern/BBPMedicAssist.cpp`, `Code/BF2/AI/AIDLL/AI/Main/AIPlayerCourier.cpp`

### The ClusterNodeManager destructor reads the chain link before deleting the record

- **Retail:** The destructor walks the hashed path-finding records, deletes each record and then
  reads the deleted record's next link at `+8` to continue the walk: a use after free at AI teardown
  (Linux ia-32 `libaidll.so` `0x3201E0`, delete at `0x32025B`, read at `0x320269`; the same order in
  `AIDLL_w32ded.dll` `0x10171350` and in `AIDLL.dll` at `0x100DA4D2`).
- **OpenBF2:** Reads the link first, then deletes the node and the record: the same walk, the same
  frees, the same counters.
- **Applies to:** Client and server, wherever the AI library is loaded; all platforms.
- **Retail clients:** Only the order of a read and a free during AI teardown inside the process
  changes; nothing on the wire changes.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPathFinding/Cluster/ClusterNodeManager.cpp`

### Bots no longer act on unset stack values

- **Retail:** Two decisions of the bot code read a local variable that nothing has written.
  - `CarControl::actionStatusDecision` and `TankControl::actionStatusDecision` measure the free
    space around the vehicle with navigation-mesh rays and skip a ray whose surface status is 4.
    `traceKnown` writes that status only when the ray enters another polygon (`AIDLL_w32ded.dll`
    `0x1009FC70`, its only write at `0x1009FE6D`), so a ray that ends inside the starting polygon
    leaves it as it was. The local has no start value (`AIDLL_w32ded.dll` `[ebp-1]`: first read at
    `0x101CBB5A` for cars and `0x101C5983` for tanks, no earlier store in either function). When the
    leftover byte is 4 the driver ignores the ray and misjudges the space in front.
  - `BFObjectEnvironment::collideLineWithObjects` and the predicate form of `collideLineWithWorld`
    pass an unset surface number to `ObjectManager::intersectLine`. For a soldier the ray test does
    not write it (`bf2_w32ded.exe` `0x6E0130`: the bone's material stays in a local at `0x6E0361`)
    and still asks the predicate about it (`0x6E0398` to `0x6E03A3`). The Windows compiler placed
    the variable over the flag argument, or over the stored hit pointer (`0x743E07`, `0x743D17`),
    neither of which names a see-through material, so the Windows server answers correctly by
    luck. In another build the value is whatever the stack holds; when that is the number of a
    see-through material, a soldier standing in the line of sight does not block it.
- **OpenBF2:** Both variables start at zero: no surface status, and the default material, which is
  not see-through. Later rays still reuse the previous ray's value, as on retail.
- **Applies to:** Client and server, wherever bots run; all platforms.
- **Retail clients:** Bot decisions inside the hosting process. No message, protocol or file format
  changes.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPlanInterpreter/CarControl.cpp`, `TankControl.cpp`;
  `Code/BF2/AI/AIInterface/BFKnowledge/BFObjectEnvironment.cpp`

### Bots' navigation mesh ends at the combat area

- **Retail:** a level ships one set of bot navigation meshes (`AIPathFinding/Infantry.qtr` and `Vehicle.qtr`, with their
  clusters), while combat areas belong to a game mode and size. `AIPathfinding::initMaps` (ELF `libaidll.so` `0x3A40D0`)
  only runs each map's own setup and nothing compares the mesh with the running layer's areas, so a mesh made for a larger
  layer stays open outside the area. Bots path through it, leave the area and are killed by its timer. To see it, play a
  level whose mesh covers more than the layer: measured on community levels at their 16 and 32 layers, 54 to 90 percent of
  the infantry mesh's polygons lie outside. The meshes of the shipped levels already end at their 16 layer's area.
- **OpenBF2:** once the level is loaded, `QuadTreeManager::blockPolygonsOutsideCombatArea` closes every polygon whose
  centre lies outside the areas that apply to ground units of both teams (material 0, the value the shipped generator gives
  to what lies outside) and recomputes the cost of crossing the clusters that lost one. A level without such an area, or
  with `CombatAreaManager.use 0`, is left alone. The standard error stream gets one line per mesh with the number closed.
  A bot pushed outside keeps its last valid polygon, which lies inside, and walks back to it.
- **Applies to:** servers and local games, on all platforms. The environment variable `OPENBF2_NAVMESH_COMBATAREA=0` keeps
  the shipped behavior.
- **Retail clients:** unaffected; the meshes live in the AI library, which runs on the server only, and nothing about them
  is sent.
- **Source:** `AI/AIDLL/AI/AIPathFinding/NavMesh/QuadTreeManagerCombatArea.cpp`, `AI/AIDLL/AI/Main/AIPathfinding.cpp`,
  `AI/AIInterface/BFKnowledge/BFGame.cpp` (`isInsideGroundCombatArea`). Written by AverageAlien
  ([github.com/AverageAlien/OpenBF2](https://github.com/AverageAlien/OpenBF2), `57780727`).

### AI control-point queries reject missing IDs

- **Retail:** `BFGame::getOwnerOfControlPoint`, `getControlPointTakeOverCounter` and
  `getControlPointInfo` dereference the result of the control-point map's `find` without an
  end check (`BF2.exe` `0x8164E0`, `0x816520`, `0x816560`; Linux ia-32 `bf2` `0x83FF220`,
  `0x83FF270`, `0x83FF2C0`). `AIStrategicArea::postLoadInit` passes its scripted ID to the
  info query and discards its return (`AIDLL.dll` `0x1006BB30`, call at `0x1006BB81`;
  Linux ia-32 `libaidll.so` `0x337E20`). An absent ID reads past the map's end node and can
  crash during level loading. Highway Tampa's installed `server.zip` has an empty
  `GameModes/gpm_cq/16/AI/StrategicAreas.ai` and control points 101, 103, 104 and 109 in
  that layer's `GamePlayObjects.con`. Its `GameModes/sp1/16/AI/StrategicAreas.ai` instead
  names 602 (`CPNAME_MC_SP16_hotel`), 604, 603 and 601; none belongs to the conquest layer,
  and the sp1/16 gameplay file defines no control points at all. The hotel is the first area
  in name order, so loading those strategic areas reaches missing ID 602 first.
  `AIStrategicArea::init` itself reads no control-point object: AIDLL.dll `0x10065DEF`
  loads the cached `IAITerrain` pointer from `0x10160E60`, dereferences its vtable at
  `0x10065DF5` and calls terrain altitude at `0x10065E04`. It then reads the pathfinding
  singleton (`0x10065E1E`) and queries used maps/polygons. Post-load's position and radius
  values cannot make a null terrain pointer safe. The owner's native crash report
  (`bf2_client-2026-11-24-235450.ips`, `init()+46`, `rdi=0`) identifies that terrain
  dereference. Retail also requires a live terrain adapter here; surviving an unchecked
  end-node read is heap-dependent undefined behavior, not a retail missing-area policy.
- **OpenBF2:** Tests for the end iterator in all three queries. A missing ID returns neutral
  owner 0, capture progress 0, or false with position, radius and active outputs zeroed.
  Existing IDs keep their live queries, including position and radius for points that cannot
  change teams. No map entry is inserted, and content files are unchanged. Defined failure
  outputs also cover AI callers that discard the info result. The info query's Boolean now
  reports ID existence, while `active` still reports whether the point can change teams.
  Retail returns `active`; every existing production caller discarded that Boolean. The
  area position/radius helper now propagates existence so a fixed-team main base remains valid.
  This is an intentional internal return-contract change between rebuilt images, with no
  signature, virtual-slot or object-layout change; rebuild the host and AIDLL together.

  Before any post-load area initialization, the strategic-object manager logs and removes
  control-point areas whose IDs are absent. It unlinks both neighbor vectors, name tables,
  active selection and category entries, deletes their waypoints and areas, and compacts
  the object/category indices and surviving waypoint keys together. Deferred array pointers
  are initialized to null so rejected areas can be destroyed without running their deferred
  constructor work. Debug primitives are cleared using their old indices before compaction.
  Bounded areas are retained. An empty roster skips `SAI::update` before strategy/planning
  work; respawn/position notifications and owned-point tests also reject a null closest area.
  This avoids publishing a phantom neutral target or ordering bots toward the zero position.

  The AI-side consumer audit covers area owner/capture updates, takeability, radius/order
  positioning, SAI owned/takeable queries, `VehicleUrgencyCalculator`, all three
  `BBPFireInfantery` flag branches, squad taking-flag checks, and `BotSpawner`'s spawn-group
  control-point IDs. They use surviving areas, the guarded BFGame queries, or already reject
  a null closest object. Strategies store type/status modifiers rather than control-point IDs;
  their area lists and bot orders are populated from the filtered manager roster. This does
  not initialize a missing terrain adapter: a valid area still requires terrain and pathfinding.
- **Applies to:** Client and server, all platforms. This is a shared retail fix under the rule
  above, rather than an omission limited to a native platform arm.
- **Retail clients:** The change handles invalid local AI lookups. It changes no network interface,
  control-point ID, packet, state transition or file format; valid geometry, ownership,
  capture eligibility and retail-client communication are unchanged. It does not supply
  missing AI/navigation content.
- **Source:** `Code/BF2/AI/AIInterface/BFKnowledge/BFGame.cpp`;
  `Code/BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicArea.cpp`,
  `AIStrategicObjectManager.cpp`; `Code/BF2/AI/AIDLL/AI/AIStrategic/SAI.cpp`;
  `Code/Tests/aidll/control_point_lookup_runtime.cpp`, `control_point_area_runtime.cpp` (headless regression check,
  `bf2_control_point_lookup_check`).

### Release the input buffer on rejected BAF versions

- **Retail:** The version check in `BoneAnimation::load` returns before releasing the file buffer
  for versions other than 4 (loader locations below).
- **OpenBF2:** [CHOSEN, not recovered] [Issue 8](https://github.com/Ryan1490/OpenBF2/issues/8).
  `BF2_ANIM_BAF_CLEANUP=1` scopes the buffer to the load, rejects an incomplete version word
  or a short read, and clears both shared cursors. Loading still requires serialization.
  This does not validate the rest of a malformed version-4 file.
- **Applies to:** Windows client only, off by default. No change to valid data or the protocol.
- **Source:** `Code/BF2/Animation/BoneAnimation/BoneAnimation.cpp`

### Report the BAF reload result

- **Retail:** `BoneAnimation::reload` (Linux ia-32 `0x083387D0`) discards the loader result and
  reports success even when the new version is rejected.
- **OpenBF2:** [CHOSEN, not recovered] [Issue 8](https://github.com/Ryan1490/OpenBF2/issues/8).
  `BF2_ANIM_BAF_RELOAD=1` returns the actual loader result. Failed reloads still leave the
  clip unloaded. A subsequent explicit load can recover it.
- **Applies to:** Windows client only, off by default. No change to successful loads or the protocol.
- **Source:** `Code/BF2/Animation/BoneAnimation/BoneAnimation.cpp`

### A grenade pull is cancelled when the weapon is put away

- **Retail:** while a thrown weapon is pulled back (fire state 2 or 3) no other weapon can be
  selected, and only the release of the fire button ends the pull. Putting the weapon away resets
  its button counters, so the release is never delivered, and `ThrownFireComp::enable`/`disable`
  keep both the fire state and the requesting-fire flag. A soldier killed while holding the alt
  fire button of a grenade and then revived holds a weapon stuck in the throw animation and cannot
  change weapons. Evidence: Linux ia-32 `bf2` `ThrownFireComp::enable` `0x826F6C0`, `disable`
  `0x826F710`, `reset` `0x826F7D0`, `GenericFireArm::disableWeapon` `0x8252310`,
  `isUnselectable` `0x8251EB0`; Windows `bf2_w32ded.exe` `enable` `0x5AEA30`, `disable`
  `0x5AEA60`, `reset` `0x5AEAF0`. `[INFERRED]` The death and revive order that triggers it.
- **OpenBF2:** enabling or disabling a thrown weapon cancels a throw that has not launched: the
  requesting-fire flag is cleared and a fire state of 2 or 3 returns to idle. Nothing is thrown
  and no ammunition is used. A pull interrupted by a ladder or water is cancelled too.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** No packet, event or file format changes. The server no longer keeps the
  weapon in the throw. A retail client keeps its own copy of the state, so it may still show the
  stuck weapon until the right fire button is pressed and released again. Not run against a
  retail client.
- **Source:** `Code/BF2/Game/Objects/Weapons/FireComponents/ThrownFireComp.cpp`

### A ricochet never leaves into the surface it bounces off

- **Retail:** `DefaultRicochetComp::ricochet` mirrors the velocity and then turns it within a fixed
  cone of 0.2 (`BF2.exe` `0x0061A3D4`..`0x0061A464`, `bf2_w32ded.exe` `0x005B98FE`..`0x005B998E`).
  Nothing checks the result. A flat bounce can point back into the surface, and the round goes on
  through it.
- **OpenBF2:** Such a way is mirrored out again, and no bounce leaves flatter than 0.3 degrees. The
  cone stays random, and other bounces are unchanged.
- **Applies to:** Client and server, from the same tick seed.
- **Retail clients:** They keep their own way, so they draw such a bounce differently. The server
  decides hits.
- **Source:** `Code/BF2/Game/Objects/Projectiles/RicochetComponents/RicochetExit.h`,
  `DefaultRicochetComp.cpp`; `Code/Tests/ricochet_exit.cpp` (`bf2_ricochet_exit_check`)

### A ricocheted round without `ObjectTemplate.minDamage` keeps its damage loss

- **Retail:** `GenericProjectile::getDamage` answers the least damage as soon as it is not below the
  damage of the round. Without `ObjectTemplate.minDamage` the least damage is the full damage of the
  template, so the first ricochet takes nothing from such a round, and it deals its full damage again.
- **OpenBF2:** From a ricochet to its next launch a round without that line keeps the damage that the
  ricochet left. Penetration is unchanged. So is a projectile that bounces by itself: a mod may give
  its grenades the ricochet component, and they touch the ground many times.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** The server decides damage. Nothing on the wire changes.
- **Source:** `Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp`

### BoneAnimation::load keeps channel samples inside the declared sample block

- **Retail:** The `.baf` loader allocates the declared number of 16-bit samples per bone and then,
  for each of seven channels, reads a count and copies that many samples to the running offset.
  Nothing compares offset + count with the declared number, so a malformed animation file overruns
  the heap block (Linux ia-32 server `0x8338820`, copy at `0x8338D1F`; the same loop in `BF2.exe`
  `0x7FD1F0`). Not reproduced with a real file.
- **OpenBF2:** Clamps each channel's count to what is left of the bone's sample block and advances
  the file cursor by the clamped amount. Files whose channels fit their declared block load
  identically.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Only the parsing of a local animation file whose channels exceed their
  declared block changes; files that fit load identically, and nothing on the wire changes.
- **Source:** `Code/BF2/Animation/BoneAnimation/BoneAnimation.cpp`

### The skeleton loader keeps a bone name inside its 256-byte buffer

- **Retail:** The version-2 skeleton loader reads a 16-bit name length per bone and then reads that
  many bytes into a 256-byte stack buffer with no bound (Linux ia-32 server `0x834AE10`: length read
  at `0x834B0BB`, name read at `0x834B0DB`). A length above 256 overruns the stack, and the name is
  terminated only by the file's own zero byte. Whether the Windows images do the same is not known.
- **OpenBF2:** Reads at most 255 bytes into the buffer, skips the rest of the name in the stream and
  terminates the string.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** A local file is parsed. The 20 shipped skeletons (names up to 19 bytes, each
  with its zero byte) load identically, and no protocol or file format changes.
- **Source:** `Code/BF2/Animation/BoneAnimation/Skeleton.cpp`

### Console run and include free the script buffer on a short read

- **Retail:** `OldConsole::run` and `OldConsole::include` allocate the file size plus 2 bytes with
  `new[]`. When `File::read` returns fewer bytes than the file size they set
  "Could not read file: ...!" and return false without `delete[]`, so the buffer leaks (Linux ia-32
  server: `run` `0x844D980` from `0x844DB96`, `include` `0x844E9E0` from `0x844ED31`; `BF2.exe`:
  `run` `0x6A11F0`, `include` `0x69DBA0`).
- **OpenBF2:** Both failure paths free the buffer before they return false. The message, the
  restored access level and the return value are unchanged.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Only process memory changes; nothing is sent or received differently.
- **Source:** `Code/BF2/IO/Console/Console.cpp`

### tool::getAsString no longer writes past its string

- **Retail:** `tool::getAsString` builds `std::string(getPtr())`, whose length comes from `strlen`
  and not from the stream size, and then writes a NUL at `data + getSize()` (Linux ia-32 server
  `0x8329DE5`; `bf2_w32ded.exe` `0x6EF6F0`; `BF2.exe` `0x730D40`). When the stream size exceeds the
  C-string length, that write lands past the string's storage. It serves `Object.printScript` and
  `ObjectTemplate.printScript`, among others. No such stream was shown on retail.
- **OpenBF2:** Returns `std::string(getPtr(), getSize())`: exactly the stream's bytes, the same text
  for scripts without an embedded NUL, and no write outside the string.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Only the text of a console command's answer is built here, and it is the same
  text for every script without an embedded NUL. No message changes.
- **Source:** `Code/BF2/Scene/Object/ToolObject/ObjectTemplateAdm.cpp`

### socket.inet_ntop no longer writes one byte past its buffer

- **Retail:** CPython 2.3.4's `socket_inet_ntop` zeroes `sizeof(ip) + 1` bytes. In the Linux ia-32
  server's `libdice_py.so` (`0xA9557`) the 17-byte buffer is cleared with 18 bytes, so the last zero
  lands on the low byte of the stack-protector value that the function checks before it returns
  (`0xA961D`); where that byte is not already zero, the process aborts. The amd-64 build only writes
  padding, and the Windows `dice_py.dll` has no `inet_ntop`. Reached only when a script calls
  `socket.inet_ntop`; the stock server scripts do not.
- **OpenBF2:** The POSIX branch zeroes exactly `sizeof(ip)` bytes. Results are unchanged:
  `inet_ntop` is given `sizeof(ip)` as its limit, terminator included.
- **Applies to:** Client and server, wherever a game is hosted; Linux and macOS.
- **Retail clients:** Only the Python socket module inside the hosting process changes; no game
  message does.
- **Source:** `Code/BF2/External/python-embedded/py-src-2.3.4/Modules/socketmodule.c`,
  `Code/BF2/External/python-embedded/linux/README.md`

### POSIX mutexes are recursive

- **Retail:** The Linux image creates `dice::hfe::Mutex` with `pthread_mutex_init(p, NULL)`, a
  non-recursive mutex (Linux ia-32 server `0x83D2CC0`), while shared code relocks on one thread:
  `CBF2VoipServer::Shutdown` locks its mutex (`0x84EC920`) and calls `ReleaseAllInstances`, which
  locks it again (`0x84EC6CD`). That path deadlocks on itself. The Windows voice server uses
  critical sections, which allow it. No retail hang is known; on quit the Linux server's `main`
  never destroys the game.
- **OpenBF2:** POSIX mutexes are created with `PTHREAD_MUTEX_RECURSIVE`, which matches the Windows
  critical sections. A thread may lock a mutex it already holds; other threads are excluded as
  before. The hang this prevents was seen at local-host shutdown on macOS.
- **Applies to:** Client and server; POSIX builds only (Linux and macOS).
- **Retail clients:** Lock behavior inside the process only. Nothing on the wire changes.
- **Source:** `Code/BF2/Core/Mutex.cpp`, `Code/Tests/mutex_runtime.cpp`,
  `Code/Tests/voip_server_shutdown_runtime.cpp`

### An effect that does not compile is tried once

- **Retail:** `EffectManager::getEffect` (`RendDX9.dll` `0x10035900`) keeps only the effects that
  compiled. `RaShader::begin` (`0x1004B410`) builds a shader that has none before every draw, so an
  effect the compiler refuses is compiled again, over ten profile pairs, at each draw of each frame.
  One such file in a mod takes a third of a second per frame, with no message.
- **OpenBF2:** The effect manager keeps the names it could not compile and answers null for them until
  it empties its cache or the shader settings change. The compiler's message goes to
  `RendDX9Rebuilt.log`. A missing file is still looked for each time.
- **Applies to:** Client and editor.
- **Retail clients:** Local rendering only; nothing on the wire changes.
- **Source:** `Code/BF2/RendDX9/Ra/EffectManager.cpp`

### Win32 crash dumps are written: no doubled separator in the dump name

- **Retail:** The crash handler names the dump `<directory>` + `\bf2_v<build>.dmp` (`BF2.exe`
  `0x402000`), although the directory already ends in the separator after `dmp` (`0x6C6400`), so the
  name has a doubled separator. The writer (`0x433A90`) opens it as `\\?\<name>`, a prefix that
  turns off path normalization, and skips the dump when `CreateFileW` fails. A probe on Windows 11
  gets `ERROR_INVALID_NAME` for such a name; a retail crash was not observed. `bf2_w32ded.exe` has
  the same code (`0x401410`).
- **OpenBF2:** `crashDumpFileName` leaves out its separator when the directory already ends in one,
  so the dump is written into the `dmp` folder below `<Documents>\Battlefield 2`.
- **Applies to:** Client and server; Windows x86 and x64.
- **Retail clients:** The fix changes only the name of a local file that a crashing process writes;
  nothing on the wire changes.
- **Source:** `Code/BF2/Game/Main/BF2.cpp`, `Code/Tests/w64_crash_dump_runtime.cpp`;
  [#58](https://github.com/kr4uzi/OpenBF2/issues/58)

### A repaired wreck gets its AI object back

- **Retail:** At zero hit points `ArmorGLComp::onDestroyedObjectAI` (`BF2.exe` `0x686C80`) replaces a
  vehicle's AI object with its `<aiTemplate>_wreck` object, or with none. With
  `armor.canBeDestroyed 0` and `armor.canBeRepairedWhenWreck 1` the wreck stays and can be repaired
  back to life, but the repair branch of the armor update only restores the LOD and posts message 25:
  the live vehicle keeps the wreck's AI object, or none, so the bots see a wreck (or nothing) in a
  working vehicle. Observed in game: a repaired WASP wreck never gave its AI back.
- **OpenBF2:** `ArmorGLComp::restoreAIObjectAfterRepair` rebuilds the AI object from
  `ObjectTemplate.aiTemplate` on that repair, as `SimpleObject::aiObjectCreateWithInstance` does at
  creation, for the same classes the swap applies to (not soldiers, not DestroyableObjects), in bot
  games only.
- **Applies to:** Server (the AI runs there).
- **Retail clients:** Server-side AI state only; nothing on the wire changes.
- **Source:** `Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp`

### No abort when an enemy boards an empty vehicle with a default team

- **Retail:** `PlayerControlObject::updateTeam` (ELF `0x819D390`) seeds the team with the seat's
  default team and calls `abort()` when an occupant's team differs. A vehicle spawned with
  `teamOnVehicle` gets its spawner's team as default team, so the first enemy to board it empty
  (a bot taking an enemy vehicle, or a player) closes the game. Mod makers report AI crashes with
  `teamOnVehicle` / `dontClearTeamOnExit`.
- **OpenBF2:** As BF2142 (`0x5C9500`): the first seat with a player gives the team, an empty
  vehicle the default team. Two occupants of different teams keep the first one's team; no abort.
- **Applies to:** Server.
- **Retail clients:** The vehicle's team is replicated as before; an empty vehicle keeps its default
  team.
- **Source:** `Code/BF2/Game/Objects/Game/PlayerControlObject.cpp`

## Bot combat (AIX build, `feat/aix-bot-combat`)

The entries below are `[CHOSEN, not recovered]` corrections of retail AI behaviour, observed in game
on the AIX_Extended mod (Wake Island, Dalian Plant) with the diagnostic log of the branch. They change
server-side AI decisions only; nothing on the wire changes and retail clients are unaffected.

### aim lead

- **Retail:** `MouseControl` halves the target's angular-speed feed-forward when the aim error and the
  target's motion have the same sign, i.e. while the aim trails the target, so a turret keeps a steady
  lag (1.4 to 11 deg measured on the WASP, the UH-60 gunner and the Type 98).
- **OpenBF2:** The term is halved when the aim is ahead of the target instead.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPlanInterpreter/MouseControl.cpp`

### air-target vertical tolerance

- **Retail:** `BAPCConPrecision` allows a tenth of the upper vertical error below the target, which keeps
  a soldier from firing into the ground; against an aircraft it blocks most shots.
- **OpenBF2:** Against an aircraft the vertical tolerance is symmetric, the allowed miss is at least 4 %
  of the distance (the weapon's `allowedDeviation` stays the minimum), and within 200 m the angle limit
  is at least 15 deg and the miss at least 12 m.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotActionPlan/BAPCConPrecision.cpp`

### indirect fire gate

- **Retail:** The lateral error is taken from the horizontal parts of the barrel and aim directions, which
  a high arc shrinks by its cosine (about 1/7 at 82 deg), and a static seat skips the elevation test, so
  artillery fired 1 to 2 deg off.
- **OpenBF2:** An indirect weapon is judged on where the round lands: lateral = azimuth error x
  horizontal distance, range = elevation error x the range's sensitivity to elevation (2 R / |tan 2e| on
  flat ground, capped at 40 R).
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotActionPlan/BAPCConPrecision.cpp`

### high-arc restart

- **Retail:** Every solve of a high arc pulls the previous angle halfway back to 1.508 rad, so the
  iteration restarts and the elevation oscillates.
- **OpenBF2:** A high arc resumes from the previous solve's angle.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotActionPlan/Aimer.cpp`

### fire correction

- **Retail:** A correction shot is booked and measured (`event_shotHit` / `event_shotMissed`), but the
  correction is zeroed before every aim (`BAPAAimAt::correctAim`).
- **OpenBF2:** An indirect weapon keeps the offset learnt from its misses on the same target while that
  target stays within 20 m of where it was, for 60 s.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBot/BotMain.cpp`, `AIBotActionPlan/BAPAAimAt.cpp`

### guided fire before the lock

- **Retail:** `BAPConWeaponHasLockOnTarget` tests only that the firearm designates an object, which it
  does from the start of the acquisition, so bots fired unguided missiles; it also ignored the plan's
  target.
- **OpenBF2:** The lock must be complete, on the plan's target or an object sharing its primary object.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotActionPlan/BAPConWeaponHasLockOnTarget.cpp`

### flares on launch

- **Retail:** The flare countdown starts on the launcher's lock (status 1), so bots dumped their flares
  before any missile was fired.
- **OpenBF2:** It starts when a missile is in flight (status 2), 0.3 s later.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAUseFlareOnMissileLock.cpp`

### aircraft return point

- **Retail:** A jet outside the battle zone flies back to (worldSizeX / 2, 200, worldSizeZ / 2), but the
  world is centred on 0, so planes left the map towards a corner.
- **OpenBF2:** The return point is the world centre.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotBehaviourPattern/BBPFire3d.cpp`

### aerial height map bounds

- **Retail:** `AerialHeightMap` indexes its grid unchecked; a plane predicting its path past the map
  edge reads outside the array and the server crashes.
- **OpenBF2:** The cell is clamped to the grid's edge.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPathFinding/AerialHeightMap/AerialHeightMap.cpp`

### bot rearm of small magazines

- **Retail:** A bot's weapon gets 12.5 % of its capacity back every 6 s, rounded down to an integer,
  so a weapon with fewer than 8 rounds (bombs, missiles) never refills.
- **OpenBF2:** The fraction is carried over between refills.
- **Source:** `Code/BF2/AI/AIInterface/BFKnowledge/WeaponObject.cpp`

### vehicle spawn points

- **Retail:** The bot spawner weighs only control-point spawn groups, so bots never spawn in a vehicle
  with a spawn point.
- **OpenBF2:** The game marks the spawn groups created by vehicles (`aixVehicleSpawnGroups`,
  `IAIGame::isVehicleSpawnGroup`, appended at the end of the interface); they count with the weight of
  the nearest strategic object times `aiSettings.setVehicleSpawnWeight`. 0, never, without a line of
  the mod ([mod-functions.md](mod-functions.md)).
  Squad-leader groups, dynamic too, stay reserved to their squad as in retail.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIStrategicMap/BotSpawner.cpp`,
  `Code/BF2/Game/GameLogic/SpawnSystem/SpawnManager.cpp`, `Code/BF2/AI/AIInterface/BFKnowledge/BFGame.cpp`

## Sound rework (AIX build, `feat/sound-impact`)

Deliberate changes to the client's sound engine, `[CHOSEN, not recovered]`. They are there for a mod that turns them on in its `Settings/Sound.con`:
`sound.setProperty "sound-rework" 1` ([mod-functions.md](mod-functions.md)). Without that line the mix is the one of retail, except
for the output limiter and the larger source pool, which are chosen when the OpenAL context opens. Nothing has to be added to a sound
template: the category of a sound comes from the object that plays it, the rest from the distances it already has. Every key below
is set in the same way.

### shot variation

- **Retail:** A looping fire sound moves its random pitch and volume when a 30 Hz estimate of the loop wraps, so the
  change falls anywhere inside a shot.
- **OpenBF2:** A loop with a random `pitchEnvelope` or `volumeEnvelope` is rendered pass by pass and changes exactly at
  the start of each one. Single-shot loops with several recordings also change recording. `shot-variation-exact`.
- **Source:** `Code/BF2/Sound/SoundEngine/OpenALSample.cpp`, `Code/BF2/Sound/SoundEngine/SoundFile.cpp`

### load on the main thread

- **Retail:** The sound update runs inside the 30 Hz simulation step, so one frame in every few carries both.
- **OpenBF2:** It runs in the next drawn frame, which has no simulation step (`spread-load`). A step that finds one
  still waiting runs both, so nothing is ever later than one step.
- **Source:** `Code/BF2/Sound/BfSound.cpp`

### voices

- **Retail:** A one-shot sound that loses its voice starts again from the top five ticks later, and a sound that waited
  for a voice can start up to two seconds late. Streamed sounds start on a single 46 ms buffer.
- **OpenBF2:** It goes on where it would be by now (`resume-cut-sounds`); one that waited longer than
  `late-sound-limit` seconds is dropped. At least `min-voices` voices (192), a priority and a limit of simultaneous copies per
  category (`<category>-priority`, `<category>-max-instances`), four buffers queued at the start.
- **Source:** `Code/BF2/Sound/SoundEngine/BfSoundEngine.cpp`, `Code/BF2/Sound/SoundEngine/OpenALSample.cpp`,
  `Code/BF2/Sound/SoundEngine/OpenALProvider.cpp`

### listener and source width

- **Retail:** The listener turns at 30 Hz, and every sound is a point: in stereo the far speaker is silent from 60
  degrees on, so a sound jumps across when the camera turns.
- **OpenBF2:** The listener follows the camera of every drawn frame (`listener-smooth`), and sources have a radius
  proportional to their distance (`source-width`, `<category>-width`).
- **Source:** `Code/BF2/Sound/BfSound.cpp`, `Code/BF2/Sound/SoundEngine/OpenALSample.cpp`

### categories

- **Retail:** A sound has no category; every template carries its own level and distances.
- **OpenBF2:** `classifySounds` goes over the loaded templates before the sound files load. A firearm is what its
  projectile makes it (`weapon`, `heavy`, `cannon`, `launcher`; its other sounds are `handling`), the effects of a
  detonation and of a destroyed vehicle are `explosion`, an engine or a seat belongs to its vehicle (`jet`, `heli`,
  `tank`, `apc`, `antiair`, `jeep`, `boat`, else `vehicle`; from `vehicleHud.vehicleType`, then the vehicle category
  and type), material row 5500 gives `footstep` and `death`. Also `projectile`, `soldier`, `impact`, `voice`,
  `interface`, `ambience`, `other`. The file path only decides for sounds no object claims.
  Two things a gun plays are not shots: its empty cases are `impact`, a supply drop or a target marker its vehicle.
- **Keys:** `<category>-priority`, `-max-instances`, `-width`, `-gain`, `-range`, `-bass` (read when the files load),
  `-duck`, `-yield`; `sound-impact` scales gain, range, bass and duck together.
- **One object:** `sound.setProperty "gain:<pattern>" 1.3`, `"range:<pattern>" 1.5`, `"<category>:<pattern>" 1`. The
  pattern is looked for in the sound template, every object that carries it and the file paths. Level and range rules
  apply at the next sound update.
- **Voices:** A sound too faint to hear no longer takes a voice from another.
- **Log:** `BF2_SOUND_LOG=1` writes `SoundClasses.log` (every template, its category and why) and
  `SoundPlainLoops.log`.
- **Source:** `Code/BF2/Sound/SoundClassifier.cpp`, `Code/BF2/Sound/SoundEngine/SoundCategory.h`,
  `Code/BF2/Sound/SoundEngine/SoundMix.h`

### recordings by distance

- **Retail:** A mod that records a shot from several distances can only start all the recordings at once, each with its
  own `halfVolumeDistance`. They all play at every range and each takes a voice.
- **OpenBF2:** The one-shot 3D sounds in the effects of one firearm are its layers, ordered by `halfVolumeDistance`
  (5 m or more; shell cases and `/prone/` files excepted). Two neighbours hand over with an equal-power fade, one octave
  wide, around the geometric mean of their distances; a silent layer takes no voice. The layer that plays makes up for
  the others' level, by 6 dB at most (`distance-layers-level`). A recording shared by several firearms only gives way
  where each of them has another. Shots of the local player's own soldier or vehicle keep every layer.
- **Keys:** `distance-layers` 0 turns it off, `"layers:<pattern>" 0` for one weapon.
- **Log:** `layers=` and `half=` in `SoundClasses.log`, `layered=` in `SoundMix.log` (sounds not started).
- **Source:** `Code/BF2/Sound/SoundClassifier.cpp`, `Code/BF2/Sound/SoundEngine/Sound.cpp`,
  `Code/BF2/Sound/SoundEngine/BfSoundEngine.cpp`, `Code/BF2/Game/Objects/Fx/EffectBundle.cpp`

### explosions and dynamic mix

- **Retail:** Every sound mixes at its own level; nothing makes room for an explosion.
- **OpenBF2:** Other sounds keep `mix-headroom` dB free and step back by up to `explosion-duck` dB under an explosion
  (`mix-dynamic`, `mix-release`). Explosions gain level and range (`explosion-gain`, `explosion-range`), a low layer
  generated from their own file (`explosion-bass`), lose highs with distance (`explosion-muffle`, needs EAX), dull the
  hearing when close (`explosion-shock`, needs EAX) and are delayed by the speed of sound past
  `explosion-delay-threshold` metres.
- **Source:** `Code/BF2/Sound/SoundEngine/SoundMix.h`, `Code/BF2/Sound/SoundEngine/BfSoundEngine.cpp`,
  `Code/BF2/Sound/SoundEngine/OpenALSample.cpp`

### Crossing zero preserves the destruction event

- **Retail** BF2.exe 1.50 client 0x687EB0 and 0x688117 select just one group.
  A direct positive-to-negative transition into a negative group loses the
  detached zero event. The same selection occurs in the reconstructed client.
- **Change** Play a configured zero event once before the newly selected negative
  group, preserving the client suppression gate. Only the current persistent
  group is attached. Retry a failed creation once without replaying siblings.
- **Compatibility** Local effects only. No change to HP, simulation, packet
  layout, or the behavior of unmodified clients. Test Code/Tests/armor_crossing.cpp.

### The wreck fire starts at destruction

- **Retail** Effect groups are chosen from `ceil(hit points / wreck hit points * 100)`. Right after
  destruction only a tenth of the excess damage is kept, so a vehicle with many wreck hit points
  stays in state 0: a `-1` group (the fire) waits until the wreck has lost its first percent, or
  never plays when the crash takes it straight to `-100`. A Z-8 (1200) waits up to 12 seconds.
- **Change** 0 HP and below count as -1 % at most. The zero group still plays once, before it, also
  for an arrival at exactly 0 HP.
- **Compatibility** Local effects only; HP, simulation and packets are unchanged. Groups below -1
  keep their thresholds. Test `Code/Tests/armor_crossing.cpp`.

### A damage overlay does not finish an old fade

- **Retail** A culling node's fade only advances while its parents are drawn. The low-health vignette
  sits under `NOT CloseToMedic`: healing hides it with its fade half way, and the rest of the fade is
  drawn, in red, when the healing ends at full health.
- **Change** A node bound to a damage signal that missed updates restarts from transparent. A
  revival (`ECGameLogicGLRevive` for the local soldier) clears the signals like a respawn does.
- **Compatibility** Drawing only. Test `Code/Tests/hud_logic_cull_runtime.cpp`.

### Only the listener's own soldier starts the wind

- **Retail** `BfSound` has one wind switch. Entering a closed seat turns it off, but
  `SoldierSound::update` turns it on for every occupied soldier, bots on foot included, so it plays
  inside a closed cockpit.
- **Change** Only the local human player's soldier turns it on.
- **Compatibility** Local sound only. Not covered by a fixture.

### Sounds timed on an approach

- **Retail** A projectile's only flight sound, `Looping`, starts at launch. Vehicles have no sound
  of passing by.
- **Change** Three additions, all off unless authored:
  - `ObjectTemplate.projSound.incomingPeak <seconds>` adds the sound `S_<projectile>_Incoming`. The
    client follows the arc to the terrain, the water, a building or a vehicle and plays the recording
    once, so that this moment of the file falls on the impact as the listener hears it.
    `incomingRadius` (150 m) limits it to listeners near the impact, or near the shell when they fly
    along with it (the projectile camera). A shorter flight, or a listener that comes close only
    then, starts it inside the file. The vehicle that fired is no obstacle to the arc.
  - `ObjectTemplate.projSound.loopOnDescent 1` holds `Looping` back until the top of the arc.
    `loopFadeIn` and `loopFadeOut` (0.5 s) fade it, the second when `Incoming` starts; 0 keeps it.
  - On an `Engine`, `ObjectTemplate.flybyPeak <seconds>` adds `S_<engine>_Flyby`, played once when the
    vehicle is about to pass, with `flybyRadius` (150 m), `flybyMinSpeed` (40 m/s, relative to the
    listener) and `flybyCooldown` (8 s). Not for the vehicle the listener sits in. A
    vehicle that turns off, stops or brakes before it passes fades the sound out in 0.4 s.
- **Compatibility** Client only, nothing on the network. Retail reports the commands as unknown. A projectile none of
  whose components asks for ticks gets them for its sound alone.
  The arc ignores drag. Test `Code/Tests/approach_timing.cpp`. With `BF2_SOUND_LOG=1`, `SoundTimed.log` has a line
  per shell: impacts predicted, nearest distance, whether `Incoming` and `Looping` were played.

### Streamed recordings are decoded once

Retail opens a decoder for every voice that plays an `.ogg`, and keeps the codebooks in a cache its patched libvorbis
offers. This reconstruction uses the upstream library without that cache, so each start parsed the headers again and
each voice decoded the same recording for itself. `SoundFile::readPcm` decodes a streamed file as far as some voice has
come and shares the result: later voices copy it. A file of more than 30 seconds keeps a decoder per voice; the others
share 128 MiB, and a file that nothing has read for five seconds gives its part back when the room is needed.
`shared-streams 0` restores a decoder per voice. The EAX block of a voice is only sent when it changed.

Bench, 192 voices, mean time of one 30 Hz sound update: 5.4 to 2.9 ms with four short recordings starting per update,
3.2 to 2.3 ms without them. An explosion rendered both ways is identical (correlation 1.0000, same level).

### Parts turning on a fixed object

- **Retail** The frame interpolator starts at visible roots with mobile physics. Radar dishes, wind turbines, fans and
  artillery barrels turn on a root without it, so they are drawn at the 30 Hz of the simulation. On a vehicle, a turning
  part that is last in line, with no child and no geometry of its own (it is drawn by the vehicle's mesh), is taken for
  an empty leaf and skipped as well.
- **Change** A `RotationalBundle` that turns on a root without mobile physics keeps the transform it had before the
  tick, and the interpolator blends it like the others. A last-in-line bundle with a `geometryPart` is no longer skipped.
- **Compatibility** Drawing only; the simulation's transforms are put back after each frame.

### Objects that come into view

- **Retail** Before a tick the frame interpolator stores the transforms of the objects in view, and with every picture it
  blends those that are in view then (`BF2.exe`, `storeObjectStates` and `interpolateObjectStates`; ELF 0x0813C500 and
  0x0813C910). Who has come into view in between, because the camera turned or because he moved, still has the transform
  from the last time that he was seen: he is drawn on a straight way from there to where he is, for the rest of that tick.
  The guard against teleports only looks at the height. Three minutes with bots: 47 times more than 5 m on Dalian Plant,
  241 on Wake Island, 148 on Dragon Valley.
- **Change** Only objects whose transforms have been stored for this tick are blended. The others are drawn where they are.
- **Compatibility** Drawing only; the simulation's transforms are put back after each frame. What reads a place between two
  ticks, such as the maps of the pages, gets the right one.
- **Source:** `Code/BF2/Game/Main/BF2FrameInterpolator.cpp`

### Soldiers wade

- **Retail** A soldier's contact with water is reported once, on entering. After that the last contact is the ground
  below, so steps in shallow water sound and look like steps on sand. Wading costs no speed.
- **Change** From 5 cm of water until the soldier swims, steps use the water material (1): its sounds, and its effect
  placed at the surface, in every stance, in the player's own view, up to `soldier-wade-effect-cull-distance` (60 m).
  From 0.2 m to 0.95 m of water the speed falls by up to `phy-soldier-wade-slowdown` (0, as in retail, without a line of the mod;
  0.4 suits most).
- **Compatibility** Sounds and effects are local. The speed only changes on the server's side of a soldier: in a local
  game, or on a server. A remote client predicts the retail speed, so a public server should set it to 0.
  Test `Code/Tests/water_rules.cpp`.

### Bots keep out of the water

With `aiSettings.vehicleSystem Advanced` of the mod ([mod-functions.md](mod-functions.md)), like the next two.

- **Retail** The change behaviour never asks whether a vehicle is afloat: a bot gets out of an amphibious vehicle in deep
  water and swims. A swimming bot looks for vehicles like one on land, within 75 m, and ignores boats.
- **Change** Over more than 1.1 m of water a bot stays in a floating vehicle, unless a human asks it to get out, the
  vehicle is about to explode, upside down or sunk, or the bot drives it and is stuck (it then leaves that vehicle alone
  for 30 s). It may still change seats. A swimming bot looks 120 m around, takes boats too, and rates a free seat 50
  times higher, at once instead of only 15 s after someone left it, unless its goal is closer than the vehicle, the
  vehicle drives off, or it is about to explode, upside down or sunk.
- **Compatibility** Server side, no network change. Test `Code/Tests/water_rules.cpp`.

### Bots use boats to cross water

- **Retail** A bot on foot never chooses a vehicle of type `ITNaval`, except the one a human calls it into: bots only
  sail when they spawn in a boat. Without that type they board one like a car, also where there is no water to cross.
  In both cases a driver in a boat that is nearly stopped and touches the ground gets out at once, also on departure.
- **Change** A boat is an `ITNaval` vehicle, or one whose `setVehicleMaterialCost` is lower for `DeepWater` than for
  `Ground`. A bot on foot takes one when the straight line to its squad's area has at least 80 m of water deeper than
  1.1 m, and these are at least a third of the line, unless it can walk there: the infantry's navigation mesh is divided
  once per map into the parts that are joined without deep water or closed ground. The boat then counts five times as much as another vehicle, and
  one under way is left alone. Otherwise it keeps off boats unless called. With such a crossing ahead a bot that just
  boarded stays 45 s in a boat that touches the ground. Where the mesh says that nobody walks to the goal, as on an
  islet, 20 m of deep water are enough, and the bot stays aboard until the goal is within a walk, unless it is stuck or
  the boat did not get 15 m farther within 60 s. It does not board a boat it left again for two minutes, nor any
  boat when the last one carried it 100 m or more, unless it swims; on an islet it
  only keeps off the boat it just left, for 15 s. The boat is remembered as an object: the handle of what a side knows about
  a vehicle is made anew whenever somebody gets in or out, and a bot on a beach got in and out of the same one 47 times.
  A boat about to explode is left alone.
  A bot on foot is no longer "stuck": retail clears that mark only where `BBChange` makes a bot leave a vehicle, so a
  driver once stuck in a landing craft got out of every boat it took next as soon as it touched the ground.
  `AutoController.log` has a `boat:` line per bot on foot with a crossing ahead and boat in reach, every 10 s at most,
  with the reason when the boat was refused, and one when a bot leaves a boat.
- **Compatibility** Server side, no network change. Test `Code/Tests/water_rules.cpp`.

### Aircraft sent to a ship

- **Retail** `SquadMember::moveToGoalPos` sends an aircraft to the height of the terrain there plus 70 m, a helicopter plus 20 m. Over a ship that is the
  bottom of the sea: a helicopter on its way to a carrier flies into its side.
- **Change** Where the water stands higher than the ground it counts from the water, or from the place of the order when that is higher, as the deck is.
- **Compatibility** Server side, no network change. Nothing changes over land.

### Drivers wait for passengers

- **Retail** A bot that takes the driver's seat leaves at once, also when its squad is a few metres behind. BF2142 has
  a condition for this (`AIDLL.dll` 1.51, `0x100D1CB0`, "Wait For Passengers"), used by its aircraft plan only: up to
  10 s on the ground while a seat is free and a teammate is within 75 m.
- **Change** The same wait, on land, on water and in the air. A bot at the controls of a vehicle with a free seat holds
  still for 10 s after boarding while a human of its side on foot, or a bot of its squad or one that heads for this
  vehicle, is within 75 m; and for 30 s at most as long as the nearest one keeps coming closer (2 m every 4 s). It
  leaves at once when the vehicle is full, under fire, or nobody comes, and waits once per boarding.
  `AutoController.log` has a `wait:` line when it leaves.
- **Compatibility** Server side, no network change. Test `Code/Tests/departure_rules.cpp`.

### Smoke hides from bots

- **Retail** Bots look through particles. Mods put an invisible object with a collision mesh of a see-through-proof
  material into the smoke: a wall that is there or not.
- **Change** `ObjectTemplate.smoke.radius <metres>` on a `GenericProjectile` gives it a cloud, a ball that is thick in the
  middle and nothing at its edge. It goes with the projectile and stays where that ends. `startDelay` (1.5 s from the
  launch), `growTime` (3 s), `duration` (25 s from the first smoke), `fadeTime` (6 s), `density` (1). With `fromImpact 1`
  there is no smoke in flight and the times count from the impact. A bot, and an autoController, does not see what lies
  behind 5 m of full smoke at density 1; clouds add up, and close by it still sees. This is the bots' own sight test only:
  shots, grenades and cover are not affected. What is hidden counts as out of sight, like behind a wall.
  `AutoController.log` has a `smoke:` line per bot, every 5 s at most.
- **Compatibility** Server side, no network change. Nothing changes without a radius; retail reports the commands as
  unknown. The particles are the mod's own and have to be matched by hand. Test `Code/Tests/smoke_rules.cpp`.

### Weapons say what bots use them for

- **Retail** A weapon's use is guessed when it is made: a healing, repair, ammo or revive weapon by its own flags, a
  sticky projectile is C4, anything else is a gun. So bots place mines like C4, throw grenades whenever a hidden target
  is worth it, fire smoke as a weapon or not at all, and only spawn kit 1 behaves like a sniper.
- **Change** `weaponTemplate.weaponType` names the use: `Default`, `Healing`, `Repair`, `Ammo`, `Revive`, `C4`, `Smoke`,
  `AntiTank`, `Grenade`, `GrenadeLauncher`, `Sniper`. It wins over the guess. An unknown name is ignored and logged. The settings, with
  their defaults:
  - `grenade.delay` 25 s per bot, `squadDelay` 10, `targetDelay` 15 (within 15 m, the whole side), `onlyHidden` 1,
    `minEnemies` 1, `friendlyRadius` 10 m (7 in retail), `keep` 0 grenades. Bots agree who throws.
  - `smoke.revive` 4, `cross` 3, `flag` 2, `retreat` 1: the highest that applies decides, 0 is never. `squadDelay` 45 s,
    `waitTime` 4 s behind the smoke before the bot moves or revives. At most two clouds per side in 35 s.
  - What a bot is about to throw stays in its hands (`gadget::holdsThrow`): `SquadMember::update` gives every soldier who does not fire his
    main weapon back about twice a second, and half of the smoke and of the grenades of the brain never left the hand for it.
  - `antiTank.maxShooters` 2 bots of a side per vehicle (0 = any), `moveAfterShot` 1 (10 m aside), `flank` 0 (walks round
    a slow vehicle, at most 60 m, until it sees its side or rear). Such a weapon gets no extra worth against infantry
    behind cover.
  - `revive.radius` 40 m, `maxEnemies` -1 (any); `heal.below` 0.75, `heal.radius` 75 (Healing and Repair);
    `ammo.below` 0.49, `ammo.radius` 75.
  - `sniper.overwatch` 1 (a higher place within 60 m with the squad's objective in sight, 40 s at most, then not for
    60 s), `shotsBeforeMove` 4, `moveDistance` 15 m, `priority` 1 (medics, snipers and manned guns first).

  Smoke, flanking and changes of place are plans of their own, between two decisions of the behaviours. They need a
  soldier on foot with no enemy close by, walk straight lines on the navigation mesh only, all have a time limit, and
  do not start while the bot takes a flag, revives, or its squad has a mission and a human leader; smoke for a wounded
  soldier is the exception. The bot waits until the smoke grenade is out (`delayToUse`; a
  press before that is lost) and presses until it is thrown. A throw that does not come off within 8 s is given up for
  30 s. `AutoController.log` has
  `gadget:` lines: throws, moves, their end, and why a bot held back (every 5 s per bot).
- **Compatibility** Server side, no network change. Without `weaponType` a weapon is used as before. Retail reports the
  commands as unknown. Code `AI/AIDLL/AI/AIBot/GadgetUse.cpp`, test `Code/Tests/gadget_rules.cpp`.

### Bots looked away while the grenade left their hand

- **Retail** A hand grenade leaves the hand `fire.fireLaunchDelay` after the press, 0.39 s for the M67. The plan of a bot is over with the
  press: he turns to the next target, runs on or ducks, and the grenade goes where he looks by then. In every fourth throw he was at
  something else already. `BAPConOkToThrowGrenade` asks before the press, three metres along the throw and then in a straight line to the
  target, which misses a roof or a balcony in between; and friends count only within 7 metres of it, where the grenade reaches 9.
- **Change** Whoever the brain leads (`aiSettings.botSystem Advanced`) stands and keeps his aim from the press until it is gone
  (`finishesThrow`, `hasThrown`, 1.2 s at most). Before, he follows the arc itself to what it touches first, by the speed of the weapon and
  the gravity of the level: close to the target, and further from him than the blast (`onArc`, `landsWell` in `HuntRules.h`). His own side
  is kept out of the whole blast, and out of the way to it (`oursComeBy`).
- **Measured** Four matches of the shipped maps for 64, the same seeds, about 150 hand grenades each: they went off 13 metres from what they were meant
  for, now 6 (median); within 9 metres of whoever threw them 25, now 11; he killed himself 11 times, now once; friends 13, now 9; enemies 36, now 48.
- **Compatibility** Server side, no network change. Bots of the original system throw as before. Test `Code/Tests/bot_soldier_rules.cpp`.

### What sticks is not a charge without a trigger

- **Retail** `WeaponObject::init` takes every weapon whose projectile has a `StickyCollisionComp` for C4. Mines, claymores, laser
  markers and flares that stick are run up to a tank with, planted there, and waited for in vain: they have no trigger.
- **Change** It is C4 when the weapon has a trigger as well, an `ExplosivesFireComp`; else what it is without that component. The
  shipped C4 has both. The claymores of the shipped game stick too, but have no AI template: no bot has ever used one.
  `weaponTemplate.weaponType` wins over both, and has names for the rest now: `MineAT`, `MineAP`, `Flash`, `TearGas`, `Binoculars`,
  `Grapple`, `Zipline`, `Support` ([bot-soldiers.md](bot-soldiers.md)).
- **Compatibility** Server side, no network change. Tests `Code/Tests/gadget_rules.cpp`, `bot_soldier_rules.cpp`.

### A flash blinds bots, tear gas does too

- **Retail** Both are effects on the screen of a player. A bot sees through them.
- **Change** Under `aiSettings.botSystem Advanced` a flash blinds a bot for as long as it does a player at that distance, when nothing stands
  between them; in a cloud of tear gas he sees a few metres. A mask and a closed vehicle protect him as they do a player.
- **Compatibility** Server side. `Blind.longest 0` and `Blind.gas 60` of [bot-soldiers.md](bot-soldiers.md) turn it off.

### A bot on a rope gets nowhere

- **Retail** `GrapplingHookRopeContainer::handleClimber` moves whoever is on a rope along on the machine of the player who climbs, which tells
  the others. Nobody does that for a bot: he would hang where he took hold of it.
- **Change** The server does it for bots, by the same event. Forwards is up for them, wherever they look; for a player it is where he looks.
- **Compatibility** Unmodified clients show it: they get the event a climbing player sends.

### Soldiers with an empty weapon get ammunition

- **Retail** `BBMedicAssist` multiplies what is left in all weapons of a friend and supplies him when the product is
  below 0.49 and above 0. One empty weapon (the last rocket, grenade or mine) makes it 0, so nobody comes unless he
  calls. The loop also counts the weapons of the supplying bot, not those of the friend.
- **Change** 0 counts as 0.1 for a soldier, and the loop covers the friend's weapons. If a weapon is still empty after
  20 s next to him, it is one the supplies do not fill: the bot leaves him alone for 60 s.
- **Compatibility** Server side. Vehicles as before. Code `GadgetRules.h`, test `Code/Tests/gadget_rules.cpp`.

### A reused vehicle gets its own physics back

- **Cause** Not a retail defect: the object cache keeps the body of a removed vehicle for the next one of its template
  and drops its armor component. The optional wreck physics (`ObjectTemplate.inertiaModifierForWreck`, `dragForWreck`,
  ...) forgot the intact values with that component, so a vehicle that came back kept its wreck's inertia and drag:
  a jet with 0.4 and 2 turned five times as slowly.
- **Change** `ArmorGLComp::destroy` restores the intact values before the component goes.
- **Compatibility** Only templates that use the `...ForWreck` settings.

### Obstruction rays are shared

- **Retail** Every sound casts up to three rays against the world for its first answer and keeps it
  for itself, so each short sound of a battle pays again.
- **Change** Sounds of one object within the same metre share the answer of an update, and at most 24
  older answers are renewed per update. A new sound always gets its own answer. `FrameTime.log` has
  the time as `soundrays`.
- **Compatibility** Local sound only; a renewed answer may come a few updates later.

### Firearms in the mix

- **Change** The weapon category gets gain 1.6, range 1.25 and half the ducking (`yield` 0.5). With
  gain 1.0 the headroom left rifles about 8 dB under heavy machine guns at 50 m.

### Projectiles with an armor component can be destroyed

- **Retail:** `ArmorGLComp::isInvunerable` (ELF `0x821C070`) returns true for every
  `GenericProjectile`, so `GameLogicDamage::serverGiveDamage` drops every hit on one. Mines, C4 and
  bombs whose templates carry `armor.hitPoints` can never lose them. The explosion query
  (`GameLogicExplosion::serverHandleExplosion`) returns root objects only, so a projectile stuck to
  a vehicle or a static, a child of its host, is not examined either. No projectile can hit another:
  every `GenericProjectileTemplate` gets collision group 8, and a stuck projectile also leaves the
  collision walk (`StickyCollisionComp::stickAbsolute` clears flag `0x100`; `stick` makes it a child
  outside its host's response chain). Message 24 (armor destroyed) already exists in
  `GenericProjectile::handleMessage`, sharing the timeout arm.
- **OpenBF2:** A projectile with armor takes damage. Four optional template settings
  (`ObjectTemplate.armor.destructibleInFlight`, `inFlightDamageFrom`, `friendlyDamageInFlight`,
  `detonateOnDestroy`) decide hits in flight and whether a destroyed projectile detonates. Every
  moving Point or RotationalPoint object also tests, through its own `checkObjectVsObject`, the
  armored projectiles near its path, stuck or not, so the impact takes the ordinary collision path;
  projectiles without armor still pass through each other. Explosions reach stuck projectiles that
  have their own armor, and armored projectiles the grid query misses (templates with
  `createNotInGrid`, such as bombs): damage only, by distance to their centre. An optional
  `ObjectTemplate.detonation.triggerOnProjectiles 1` (default 0, retail fuse) lets an enemy armored
  projectile flying at `triggerVictimMinSpeed` or more set off a `triggerRadius` fuse. It is tested
  every step on the relative path swept since the previous one, not at
  `weapon-detonationTriggerFreq`, and the round detonates at the closest approach. A destroyed projectile never takes the wreck state: `setUseDestroyedLod` and
  the root's flag `2048` act on the root tree, which for a stuck C4 is the vehicle it sits on. A
  detonation after destruction is credited to the last
  player who hit the projectile. A mod that sets none of these gets the defaults: destructible in
  flight by direct hits and explosions, not by its own team, detonates when armed.
- **Applies to:** Server decides; the client follows through the existing armor replication and
  projectile destruction.
- **Retail clients:** Nothing new on the wire. Hit points already replicate; detonation and removal
  use the existing events.
- **Source:** `Code/BF2/Game/Objects/GameLogicComp/ArmorProjectile.h`, `ArmorGLComp.cpp`,
  `ModuleGameLogicComp.cpp`, `Code/BF2/Game/GameLogic/GameLogicDamage.cpp`,
  `GameLogicExplosion.cpp`, `Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp`,
  `DetonationComponents/DefaultDetonationComp.cpp`, `Code/BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp`,
  `Code/BF2/Physics/ResponsePhysicsManager.cpp`,
  `Code/Tests/projectile_armor.cpp`

### Stuck projectiles never played their terrain effect

- **Retail:** `DefaultDetonationComp::detonate` plays the material end effect
  (`detonation.useMMOnEndEffect`) only when the stored impact is at most 10 ticks old
  (`tick + 10 >= now`). A C4 or a mine detonates long after it stuck, so the effect never played.
  Messages 24 and 29 (armor destroyed, time to live over) also run a "still moving" test in
  `GenericProjectile::handleMessage` that forgets the impact (material 0): a stuck projectile keeps
  the speed it stuck with while its physics is off, so a timed charge lost its effect even within
  the 10 ticks.
- **OpenBF2:** A stuck projectile (attached to a host, or its physics switched off by
  `StickyCollisionComp`) uses its stored impact whatever its age, and the moving test never counts
  it as moving: it has not moved since. Other projectiles keep the retail rules.
- **Applies to:** Client and server (the effect is played where the detonation runs).
- **Retail clients:** Nothing new on the wire.
- **Source:** `Code/BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.cpp`,
  `Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp`

### A stuck projectile forgot what it sits on

- **Retail:** `GenericProjectile::handleCollision` records every contact as the projectile's impact
  (material, normal, position, target), stuck or not. A soldier brushing a C4 stuck to a tank
  replaced the tank as the blast's direct target: the tank then took only the distance-reduced
  blast (measured: 511 instead of 950), and the push-out followed the wrong normal.
- **OpenBF2:** Once stuck (attached to a host, or its physics switched off by
  `StickyCollisionComp`), the impact recorded when it stuck stays until it comes loose.
- **Applies to:** Server decides the damage; the client records the same impact.
- **Retail clients:** Nothing new on the wire.
- **Source:** `Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp`

### A shell that touched leaves flew back up

- **Retail:** `DefaultPenetrateComp::penetrate` takes the way out from the third row of the projectile's
  own transform and gives it the incoming speed (BF2.exe `0x00619BFC`; dedicated PE `0x005B902C`; ELF
  `0x0829A9CD`). Nothing turns a projectile along its way as it flies; only its tracer is. A shell or a
  rifle grenade that was fired upwards still points up on its way down, and a hand grenade tumbles.
  Leaves let everything through (`Bushes_leaves`, material 16, `overrideNeverPenetrate 1`; so does 1007
  in AIX), without a deviation and without a loss. So whatever comes down through the crown of a tree
  leaves it at the angle that it was fired at, and flies off into the sky without going off.
- **OpenBF2:** The way out is that which it flies, turned aside by what the material says as before. What
  it points at is turned by as much, so that one which goes straight on is as it was. Bullets point where
  they fly: for them nothing changes.
- **Applies to:** Client and server.
- **Retail clients:** The server decides where it goes off. A client that shows the rounds of its own
  player at once (`localPredictOnClient`) still shows one that bounces. On a server of the original game
  our client goes on as that server does.
- **Source:** `Code/BF2/Game/Objects/Projectiles/PenetrateComponents/PenetrateFrame.h`,
  `DefaultPenetrateComp.cpp`; `Code/Tests/penetrate_frame.cpp`

### A bouncing grenade sinks where it ricochets

- **Retail:** `DefaultRicochetComp::ricochet` puts the projectile's origin on the contact point
  (stage 4 commit, BF2.exe `0x0061A562`; dedicated PE `0x005B9A92`). A projectile with bouncing
  collision (`collision.bouncing 1`) and `physicsType RotationalPoint` gets its contact resolved
  afterwards by `RotationalPointResponsePhysics::solveImpulse`, which only pushes the origin out by
  the ray's end depth. Its collision point, `centerOfCollisionOffset` below the origin, therefore
  ends inside the surface whenever the step went less deep than that offset. From there the next
  sweep starts below the face, which the ray test rejects, and the projectile falls through the
  floor. Vanilla grenades have no ricochet component; a mod that gives one to its grenades (AIX:
  M67, `centerOfCollisionOffset 0/-0.05/0`) sees a grenade come to rest on a static floor, sink
  3.5 cm into it on a soft contact, then fall through.
- **OpenBF2:** For a bouncing rotational-point projectile, the position resolved by its response
  is kept after a successful ricochet. Orientation, speed, lifetime message and damage updates of
  the component are unchanged; every other projectile keeps the retail behaviour.
- **Applies to:** Client and server.
- **Retail clients:** The server replicates projectile positions as before; nothing new on the
  wire.
- **Source:** `Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp`

### A target-distance fuse left the projectile flying

- **Retail:** `DefaultDetonationComp::updateComponent` detonates a projectile that comes within
  `detonation.detonateDistanceToTarget` of its tracked target (AA missiles, flak rounds) by calling
  the component's own `detonate` and returning (dedicated PE `0x005B7F9B..0x005B7FD3`: the call
  through the component vtable `+0x20`; ELF `0x0828E1CA..0x0828E218`). That makes the blast and
  the end effect but neither hides nor removes the projectile: only `GenericProjectile::detonate`
  does, and this path never reaches it. The missile flies on past the aircraft and can detonate
  again at each later poll (`weapon-detonationTriggerFreq`, 0.25 s) while still within reach.
- **OpenBF2:** After that same blast, the projectile is removed as `GenericProjectile::detonate`
  does it: hidden, message 32 posted (0.5 s later on a networked server), the AI told. The blast,
  its position and its effects are unchanged.
- **Applies to:** The detonating side: the server, or any image that runs a non-networked
  projectile.
- **Retail clients:** Nothing new on the wire: the projectile is removed through the existing
  hide and destroy path, as after any other detonation.
- **Source:** `Code/BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.cpp`,
  `Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp`, `GenericProjectile.h`

### Python wraps a destroyed object as None

- **Retail:** `wrapObject` tests only for a null object, then returns the wrapper cached in the
  object's Python component (`bf2_w32ded.exe` `0x535730`: null test at `0x535739`, component query
  through vtable `+0x58`, cached return at `0x5358E6`). `Object::destroy` has already run
  `PythonComp::destroy`, which drops the wrapper's reference but leaves the component attached, so a
  script that receives a destroyed object gets a freed instance and Python frees it again. Project
  Reality's server crashed this way when a disconnect fired `PlayerChangedSquad` and a script read
  the destroyed free camera (emilekm).
- **OpenBF2:** A destroyed object is wrapped as `None`, like a null object.
- **Applies to:** Client and server, wherever game scripts run; all platforms.
- **Retail clients:** Server-side scripting only; nothing on the wire changes.
- **Source:** `Code/BF2/Game/Python/py/Objects.cpp`, `Code/Tests/wrap_destroyed_object_runtime.cpp`,
  `Code/Tests/wrap_destroyed_object_runtime.py`; from emilekm/OpenBF2 `fix/wrap-destroyed-objects`

### The bit writer never reads past its source

- **Retail:** `BitStream::writeBits` loads one source byte for each destination byte the field
  touches. When the destination position is not byte aligned, a field can touch one byte more than
  it fills, so the writer reads one byte past the end of the source (Linux ia-32 server
  `0x08431280`; Linux amd-64 server `0x0079E7B0`; `bf2_w32ded.exe` `0x661440`; `BF2.exe`
  `0x6B6550`). Several game events pass a member that ends where the object ends, for example
  `CommanderCamEvent`, `HandleDropEvent` and the grappling hook container events (allocation sizes
  equal to the member's end in the Linux ia-32 server). The read can then leave the allocation and
  fault if no readable memory follows it. No retail failure is known.
- **OpenBF2:** Reads only the `(nbits + 7) / 8` source bytes of the field and uses zero for the
  extra destination byte. The POSIX builds already did this; the Windows builds now do the same.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** The bits taken from the extra byte lie behind the field, and the writer
  restores the previous contents of those bits afterwards. The written stream is the same bit for
  bit, so nothing a retail client sends, receives or relies on changes. Not run against a retail
  client.
- **Source:** `Code/BF2/IO/BitStream.cpp`

### The AI library survives missing objects and out-of-range lookups

- **Retail:** the AI library uses several lookup results without a check. A player without a
  current vehicle (dead or respawning), a weapon handle whose weapon information is gone (kit
  change, dropped weapon, destroyed vehicle), an island index past the end and a position outside
  the height grid are dereferenced or indexed directly, which can end the server with an access
  violation. Evidence read in the images: `QuadTreeManager::getIsland` is an unchecked indexed
  load (`AIDLL_w32ded.dll` `0x10152F40`; Linux ia-32 `libaidll.so` `0x31E530`);
  `AerialHeightMap::getGroundHeight` does not check the cell index (Linux ia-32 `0x3239E0`);
  `SquadCoordinator::isValidPosition` uses the current vehicle and the information lookup
  unchecked (Linux ia-32 `0x1B6B60`). Two third-party patches of the retail DLL guard further
  sites: Project Reality (`AIDLL_w32ded.dll` `0x10086605`, `0x10152F40`, `0x10167AE0`,
  `0x1017D9F8`) and the "V022" bot patch (weapon information lookups, `0x10080281` to
  `0x10103BBC`, and a cover record, `0x10098730`). `[INFERRED]` The remaining guarded sites follow
  the same pattern in the rebuilt source; no failure at those sites is known. An island index of
  -1 ended a rebuilt server once during bot spawn placement.
- **OpenBF2:** Each of these degrades instead: an island index past the end uses island 0, a
  missing quad tree finds nothing, a height cell outside the grid reads 0 (this build clamps it to the grid edge instead, see the aerial height map entry) and a non-finite
  position 9999, and the behaviour, plan or action that lacks a vehicle, weapon or cover record is
  skipped or ends. Every guard that fires writes a `[guard]` line to stderr (first 5 hits per
  site, then every 100th; with up to 8 callers on Windows, and a world position where the site has
  one), so the cause can still be found. At level load, each strategic area order position that lies
  off the navmesh is reported once per map.
- **Applies to:** Client and server (local bots run in the client); all platforms.
- **Retail clients:** The guards only act where retail reads invalid memory or can crash. Valid
  lookups behave as before. No packet, event, state transition or file format changes. Not run
  against a retail client.
- **Source:** `Code/BF2/AI/AIDLL/AI/Main/AIGuardLog.h`, `AIGuardLog.cpp` and the files that use
  `BF2_AI_GUARD`; `Code/Tests/aidll/material_query_runtime.cpp`

### The hosting player's console reaches the bots

- **Retail:** A line typed in the game console runs with end-user access, and every `aiSettings`
  command asks for more: `BF2.exe` answers "Unauthorised method!", also to the player who hosts the
  round and whose own process runs the bots.
- **OpenBF2:** The same line may call `aiSettings` commands while the player hosts the round
  (`GSIsServer`). Nothing else is opened, and on somebody else's server the original policy stands.
- **Applies to:** Client; all platforms. The dedicated server is unchanged.
- **Retail clients:** Nothing changes on the wire; bots are run by the host.
- **Source:** `Code/BF2/IO/Console/Console.cpp`

### The menu of a running game opens at once

- **Retail:** The menu key shows "menu is loading" and posts the event that opens the menu with a delay of two seconds
  (`BF2.exe` `0x404650`). Escape closes the menu only when it has been open for more than three (`0x4A3720`), counted in
  whole seconds. Nothing is loaded in the first two seconds, and nothing needs the last three.
- **OpenBF2:** The event is handled at the next update, without the message. Escape closes the menu after half a second;
  a key that is still held and repeats does not. Project Reality removes the same two waits from the retail client
  (`PRBF2.exe` `0x40482E` and the double at `0x8A2890`), and BF2CE and cassius23's fork of OpenBF2 do so too.
- **Applies to:** Client; all platforms. The dedicated server has no menu.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Main/BF2Engine.cpp`, `Code/BF2/Game/Main/BF2.cpp`, `Code/BF2/Menu/MainMenuLogic.cpp`

### The full screen starts with one change of the monitor's mode

- **Retail:** The window's own size, 800x600 at 85 Hz unless the command line says otherwise, is also the display mode the
  Direct3D device is created with (`BF2.exe` `0x454370`). At the end of the renderer's start the player's options are used for
  the first time and reset the device to their resolution (`RendDX9.dll` `0x10010365`). The monitor goes black twice, and the
  windows of other programs are moved into 800x600.
- **OpenBF2:** The device begins in the window that already covers the desktop. The first use of the options is what asks for
  the full screen, in the player's resolution.
- **Applies to:** Windows client.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Main/BF2Render.cpp`

### A click on the window leaves the game without sound and mouse

- **Retail:** The window keeps one byte for whether it has the focus and sets it from the messages of Windows. `WM_ACTIVATE`
  compares its whole `wParam` with `WA_ACTIVE` (`BF2.exe` `0x58DFC6`), so an activation by a click (`WA_CLICKACTIVE`), or of a
  minimized window, reads as "without focus". Only a `WM_SETFOCUS` that comes later (`0x58DFAB`) puts it right. Without one,
  the game runs in front of everything with its sound muted and its devices released. A window that takes no messages for five seconds, as
  during a load, is also replaced by a picture that Windows draws of it, and a click on that picture activates the picture.
  Read in the code, not tried with the retail game.
- **OpenBF2:** Once per pass the window asks Windows which window is in front (`Window::settleFocus`). The messages only tell a change
  sooner. Windows no longer replaces the window by a picture (`DisableProcessWindowsGhosting`).
- **Applies to:** Windows client.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Main/BF2Window.cpp`, `Code/BF2/Game/Main/BF2.cpp`

### A texture that is there but cannot be opened is a missing one

- **Retail:** While the client of a server loads a level, the file manager opens only files in archives, and names with `@HOME@`, `@ROOT@` or
  `png` in them. Whether a file exists is answered for all of them. The texture loader looks for the file, opens it and reads
  from what it gets without a test (`RendDX9.dll` `0x100189E7`, the null pointer used at `0x100189F8`; 1.50 image with MD5
  `f22344f3e13fd2370de2cfd528b04650`). So one loose `.dds` in a mod stops the client when it joins a server, and not
  when it hosts. Met here with the minimap that OpenBF2 writes beside a level.
- **OpenBF2:** A texture that cannot be opened is treated like one that is not there: `wantu.dds`, or none where the
  caller asks for no replacement, and a line in the log. It is not used, so altered textures are of no more use than before.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/RendDX9/TextureManager.cpp`

### A pixel shader of more than 16 KB

- **Retail:** To see for which shader model an effect was compiled, the renderer reads the code of its pixel shader into 16384
  bytes on the stack. It asks for the size first and passes that on without a comparison (`RendDX9.dll` `0x1004BCD0`: the
  frame takes 0x42DC bytes at `0x1004BCD3`, the size is asked for at `0x1004BDCF`, the code read at `0x1004BDE0`; 1.50 image
  with MD5 `f22344f3e13fd2370de2cfd528b04650`). A longer shader overwrites the stack, and the game ends while it loads a level.
  Shader model 3 allows such shaders, and those of a building in the rain are.
- **OpenBF2:** The room is as large as the shader.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/RendDX9/Ra/RaShader.cpp`

### The screen given back after a shader that does not compile

- **Retail:** An effect whose shader does not compile stays among the effects of the renderer without its Direct3D object. When the device is
  lost and given back, by Alt+Tab or another resolution, the renderer tells each of them and calls into the missing object: it reads
  the address and calls it without a comparison (`RendDX9.dll` `0x10022D94` to `0x10022D9D` for `OnLostDevice`, `0x10022EE4` to
  `0x10022EED` for `OnResetDevice`; 1.50 image with MD5 `f22344f3e13fd2370de2cfd528b04650`). The game ends there.
- **OpenBF2:** Such an effect is passed over.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/RendDX9/ShaderManager.cpp`

### Nobody is told that there are too many squads unless he makes one

- **Retail:** Coming in from the spawn screen closes the panel for a new squad (`BF2.exe` `0x74F180` calls `HudSquad::setCreateMode(false)`,
  `0x78F5E0`). For a player without a squad that function looks for a free squad whether it opens or closes the panel (the test of its argument at
  `0x78F601` counts only for one who has a squad or commands). When the side has nine, it writes "Maximum number of squads reached" and plays the
  sound of a warning (`0x78F6DA`): at every spawn, although he asked for nothing. With 64 players and bots that is most matches.
- **OpenBF2:** Closing the panel says nothing. Asking for a tenth squad is answered as before.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Menu/HudSquad.cpp`

### The leader of a locked squad is asked about the player who wants to join

- **Retail:** Whoever wants to join a locked squad has its leader asked (HUD event 17), and is told that he was (12); a full squad answers with 11.
  A dedicated server sends the number of the player or of the squad in four bytes (`bf2_w32ded.exe` `0x46002A`, `0x46008D`, `0x45FF75`; ELF
  `0x811CC20`). The client reads the word after them (`BF2.exe` `0x75A722`, `0x75AA34`, `0x75A480`) and decodes it (`0x4CBE60`). That is right only
  for its own events and for those of a client that hosts, which sends eight bytes with a coded number (`0x4E8CF9`). So on a dedicated server the
  question names another player, whom the leader then invites, and the answer names another squad. Read in the code, not tried with the
  retail game; met with OpenBF2 on both sides, where that word was 0.
- **OpenBF2:** The number is read where a dedicated server puts it, and the client's own events carry it in the same way.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire. The coded number of a retail client that hosts is not understood, as before.
- **Source:** `Code/BF2/Menu/BF2HudManagerHudEvents.cpp`, `Code/BF2/Menu/BF2HudManagerGameFilter.cpp`

### The one who led a squad before is no leader any more

- **Retail:** When another one takes the lead, a client takes the mark off the player whom its squad knows as the leader (`Squad::setSquadLeader`, `BF2.exe`
  `0x4E85C0`). Who has come into a running round has got that mark with the players themselves, and nobody has told his squads: they know no leader
  (-1), and the one before keeps his star on the map and in the list, beside the new one. In the state of a player the mark is sent only along with something
  else that has changed. Read in the reconstructed code; seen with OpenBF2 on both sides, a player who took the lead from a bot.
- **OpenBF2:** On a client the mark goes from every other member of the squad.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/GameLogic/SquadManager/Squad.cpp`

### Leaving a large level does not take seconds

- **Retail:** At the end of a level every object template that the level made is deleted. `ObjectTemplateManager::deleteAll` (`BF2.exe`
  `0x730750`) goes through the list of all templates and calls `deleteTemplate` (`0x730AA0`, slot `+0x44`) for each that has to go. That
  one takes it off the list with `std::list::remove` (`0x72FC40`), which looks at every template that is left and does not stop where it has found it.
  The time grows with the square of their number. Read in the retail code; measured with OpenBF2, which did the same: 7.2 seconds of the 9.1 that
  leaving a level of Forgotten Hope 2 took (`cmp_midway_1942`).
- **OpenBF2:** The place in the list is known where the loop stands, and the template is taken off there. The other steps, and their order, are
  the same. 0.11 seconds on the same level, 4.2 for all of leaving it.
- **Applies to:** Client and dedicated server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.cpp`

### The key of the console no longer types into it

- **Retail:** The key left of 1 opens the console, and the character of that key can land in the line.
  `BF2.exe` queues every `WM_CHAR` (`0x401000`), empties the queue when the console opens, and the
  reader (`0x446B20`) leaves out one character only, `0xA7`, the section sign of a Swedish keyboard.
  When the message comes after the opening, a French keyboard leaves `²` in front of the command,
  which then fails with "Unknown object or method!". Seen in retail and here.
- **OpenBF2:** While the console is open, a `WM_CHAR` whose scan code is that key (`0x29`) is not
  queued, whatever the layout. With the console closed nothing changes, so the key still types in chat.
- **Applies to:** Client; Windows. The other hosts give no scan code with a character and keep the
  retail behavior. So does a console moved to another key.
- **Retail clients:** Local keyboard input only. Nothing on the wire changes.
- **Source:** `Code/BF2/Game/Main/BF2.cpp`

### A charge does not stick to what has just been destroyed

- **Original:** A sticky projectile that hits something is attached to it one update later. `Object::addChild` ends the
  process when the host has been destroyed meanwhile, or when it, or what carries it, is of the projectile's own
  template. Read in the recovered code; not observed with the original programs.
- **OpenBF2:** Such a host is dropped before the attachment, and the projectile flies on to the next thing it hits. No
  event goes out.
- **Seen:** a dedicated server with 64 bots stopped after 77 minutes of play (`StickyCollisionComp::stick`,
  `Object::addChild`).
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Objects/Projectiles/CollisionComponents/StickyCollisionComp.cpp`

### Soft leaves on a card that is not NVIDIA's

- **Retail:** The renderer asks the card for `ATOC`, by which a driver makes the alpha test of leaves into coverage, and turns that on
  with the render state 181 (`rendererProbeTransparencyAA`, `RendDX9.dll` `0x1000A3E0`). The effects of leaves turn it on by the name
  `Alpha2Mask`, which stands for that state on NVIDIA cards and for `PointSize` on all others. Where another maker's driver answers for
  `ATOC`, the effects double the alpha for it and never turn it on: leaves are hard and too thick. Read in the recovered code; not
  observed with the original program.
- **OpenBF2:** `Alpha2Mask` stands for the state that the card has answered for.
- **Applies to:** Client; Windows.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/RendDX9/ShaderManager.cpp`, `Code/BF2/RendDX9/Ra/EffectManager.cpp`

### A soldier who still counts as sitting somewhere gets out first

- **Retail:** `Soldier::onEnter` ends the process when the soldier who gets into something still has a vehicle that he uses (ELF and both
  Windows programs: `abort`). Read in the recovered code; not observed with the original programs.
- **OpenBF2:** He leaves that vehicle first, as `Soldier::onExit` has it, and the log names both: a mistake in the script of a vehicle, or
  in the bots, no longer takes the server with it.
- **Seen:** Berezan_Island of AIX with bots, 16 players: a bot on foot, some fifteen seconds after the start, twice out of two. He had been in the
  `mec_jeep_paratrooper` of that mod, whose `.tweak` names parts that its `.con` does not have, and whose templates for the AI do not exist.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Objects/Game/Soldier.cpp`

### A squad does not count a gunner whose seat is gone

- **Retail:** `SquadCoordinator::chooseSquadManeuver` reads the vehicle of every member who fires without checking that it still exists
  (both images, as recovered). In the original game the gunner dies with his vehicle, so it does not show.
- **OpenBF2:** A member without a vehicle or a body is not counted.
- **Seen:** Dalian_plant of AIX, 64 players, bots: the server stopped about a second after an occupied automatic turret was destroyed.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBot/SquadCoordinator.cpp`

### A script may destroy a vehicle with its crew

- **Retail:** `setDamage(0)` in Python writes the health alone. On a vehicle with a crew, or on the soldier of a player who sits in one, the
  soldiers go with the vehicle without dying: `ObjectManager::destroyObject` ends the process on a soldier who still has his kit, or the
  player stays in his seat without a body and the next step of the bots that reads it ends the process. Seen with the original
  `bf2_w32ded.exe` 1.50 (0x6E0CF0).
- **OpenBF2:** When somebody sits there, the same call goes through the damage of the game: the crew gets out, dies, and the scripts are told as
  after any other death without an attacker. An empty vehicle and a soldier on foot are as before.
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Python/py/Objects.cpp`

### What a bot gets out of the way of may be gone

- **Retail:** A soldier who gets out of the way of a vehicle, or away from one that burns, notes its handle and makes the plan for it later. When the
  vehicle has blown up in between, `BBPAvoidCollisionInfantery::createPlan` reads the record that is no longer there and the process ends: it
  only asks whether there was a vehicle at all. `BBPAvoidCollision3d`, for aircraft, does not ask anything, nor do the plans of a driver who
  fires (`BBPFire2dDriver`) and of a bot who gets into a landing craft or changes seats (`BBPChangeLandingCraft`, `BBPChangeTeleport`).
  `BBPAvoidCollision2d` does it right. Seen in Strike at Karkand with 64 players, a bot who ran from a grenade.
- **OpenBF2:** What is gone is no obstacle. A soldier then runs from the grenade or the gas, if there is any, or makes no such plan; the others
  make no plan. Each writes a `[guard]` line, as in "The AI library survives missing objects and out-of-range lookups".
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBotBehaviourPattern/BBPAvoidCollisionInfantery.cpp`, `BBPAvoidCollision3d.cpp`, `BBPFire2dDriver.cpp`,
  `BBPChangeLandingCraft.cpp`, `BBPChangeTeleport.cpp`

### A seat that lacks an instruction

- **Retail:** A bot carries out his plan with the instructions that the AI files of the mod give the kind of seat he is in (`aiSettings.activateDefaultInterpreter`,
  `addInterpreterEntry`). `BAPInterpreter::execute` ends the process when one is missing. The files of Battlefield 2 give jeeps, landing craft
  and parachutes what it takes to aim a plain weapon (`BAPSTAimingWrapper`), but not a guided one (`BAPSTLookAtWrapper`): a bot who aims an
  anti-tank missile from there ends the server. Seen in Operation Blue Pearl and Wake Island with 64 players, in the front seat of the rubber boat.
- **OpenBF2:** Where a bot may aim a plain weapon he may aim a guided one. Any other instruction that a seat lacks ends his plan, as the code after the
  message has it, and he makes another one. `AutoController.log`: `aims a guided weapon from`, `cannot interpret instruction`.
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPlanInterpreter/BAPInterpreter.cpp`

### A bot may change sides while he lives

- **Retail:** `player.setTeam()` in Python on a living bot gives his body to the other side, but the bot keeps the number of its old record.
  The next step that looks for obstacles around him (`BotNavigation::updateObstacles`) reads a null record and ends the process. Seen with the
  original `bf2_w32ded.exe` 1.50 on Dalian_plant, 16 players. The game's own `autobalance.py` does this when a human changes sides before the
  round starts. In a vehicle it is worse: `BotMain::setSide` moves the whole vehicle, and the record of the weapons that a seat has borrowed
  from a passenger is freed twice.
- **OpenBF2:** The bot gets out of the vehicle of his old side first, and takes the record of his body for the new side at once. The steps of the
  bot manager and of his squad that did not check for a record now pass over a bot who has none for a moment.
  He joins a squad of the new side one step later, when the game has stored his team. Retail lets him join before: the squad of the bots and the
  squad of the game are then of different sides, and no order of the bot commander reaches it. It stays available, and
  `AIStrategicArea::collectAdditionalSquadResources` asks for it without end, until the watchdog stops the server after 30 seconds. An order that
  does not arrive ends that search now. He leaves
  his squad of the old side as well, also when he is dead and in no squad of the game: otherwise that squad
  asks him for his number after his player is gone, and the server ends with the round. When he led that squad, the game names the next leader
  some steps later. Until then his number may lie past the end of the list, and the squad asked whatever lies there: the process ended when
  many changed at once, or when their leader left. The first of them stands in now (`SquadCoordinator::getSquadLeader`).
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/Main/AIMain.cpp`, `Code/BF2/AI/AIDLL/AI/Main/BotManager.cpp`

### A refused seat leaves the player where he was

- **Retail:** `enterVehicle` tells the body of the player that it rides the vehicle (`Soldier::onEnter`), then asks the seat. A seat that a
  human holds refuses, and nobody tells the body. The player walks on, but each later exit asks that vehicle instead of his body. When he
  is killed at the end of a round or at `admin.restartMap`, `GameLogic::killPlayer` asks him to get out for ever, and the server stands still.
- **OpenBF2:** A refusal takes the news back, and `enterVehicle` answers false without telling the clients. Should a body still
  believe that it rides elsewhere, `killPlayer` makes it forget that instead of asking again.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** They no longer hear that a player has entered his own body.
- **Source:** `Code/BF2/Game/GameServer/GameServer.cpp`, `Code/BF2/Game/GameClient/GameClient.cpp`, `Code/BF2/Game/GameLogic/GameLogic.cpp`

### A cluster route does not bite its own tail

- **Retail:** The coarse path search keeps one node for each cluster, whichever portal the route came in by. A route that leaves a cluster
  and comes back by a portal nearer to the goal looks cheaper, so the cluster becomes the child of its own child
  (`ClusterNodeManager::updateNode`). `checkHeritage` then ends the server with "Circular heritage for ..." when the ring has at most ten
  clusters. It does not see a longer one, and `buildPath` would follow that for ever.
- **OpenBF2:** A cluster that the route already went through keeps the way it was first reached by.
- **Seen:** Berezan_Island of AIX, 16 players, bots, five seconds into the game.
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPathFinding/Cluster/ClusterNodeManager.cpp`

- **Source:** `Code/BF2/AI/AIDLL/AI/Main/AIMain.cpp`, `Code/BF2/AI/AIDLL/AI/Main/BotManager.cpp`,
  `Code/BF2/AI/AIDLL/AI/AIBot/SquadMember.cpp`

### A packet holds no more actions than the server has room for

- **Retail:** `PlayerActionManager::processReceivedPacket` reads a count of four bits and up to fifteen actions into `m_recvActions`, which
  has six and is the last member of the object. A client that sends more writes up to 252 bytes of its choice behind it, in the memory of the
  server.
- **OpenBF2:** A packet with more than six is refused, and the connection closes as after any other bad packet (reason 29).
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** They send three.
- **Source:** `Code/BF2/Game/Common/PlayerActionManager.cpp`; `Code/Tests/client_packets.cpp`

### A text is not shorter than its own header

- **Retail:** `StringManager` finds the twelve bytes of a text's header at its announced end. For a text of eight bytes it reads four bytes in
  front of the buffer, and takes 8 - 12 = 4294967292 bytes for the length of the message: the copy of it ends the server. A text that the
  server drops, for its type or its channel, is never freed.
- **OpenBF2:** A text shorter than its header is refused, and a dropped one is freed.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** They always send the header.
- **Source:** `Code/BF2/Game/Common/StringManager.cpp`; `Code/Tests/client_packets.cpp`

### A client does not free its camera on the server

- **Retail:** `ToggleFreeCameraEvent` turns on the free camera of the sender, alive or not. From then on his keys fly it, and the server sends
  what is around the camera, not around his soldier: he looks at the other side from his base.
- **OpenBF2:** The server drops the event. `sv.allowFreeCam` works as before, without it.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** They have no key for it.
- **Source:** `Code/BF2/Game/GameEvents/ToggleFreeCameraEvent.cpp`

### A client speaks for its own player only

- **Retail:** Nine events name a player, and the server believes the name: the answer to a team kill, which `tk_punish.py` counts and bans
  for (`PythonCommandEvent`), voice on and off, mute, the check of a team, a place on a rope, the shape of a rope, the direction of a guided
  weapon, tear gas, and a target or a call for help. The last one also posts any HUD event that it names into every client. The radio takes
  the two channels of the server from a client.
- **OpenBF2:** The server drops what is not the sender's own, with one line on stderr for each kind. A client may still tell of a bot in the
  gas. A target or a call carries the sender's own body, and is one of the six HUD events of the game (43, 46 to 50). The five that a player
  sends by hand are limited to ten a second, after eighty at once.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** They only speak for themselves, but for the gas: there each of them speaks for itself as well.
- **Source:** `Code/BF2/Game/Common/ClientEventRefusal.h`, `Code/BF2/Game/GameEvents/SquadEvents.cpp`, `GrapplingHookContainerDetachEvent.cpp`,
  `GrapplingHookContainerUpdateEvent.cpp`, `GrapplingHookUpdateEvent.cpp`, `PlayerTearGassedEvent.cpp`, `PythonCommandEvent.cpp`,
  `RadioMessageEvent.cpp`, `SpottedEvent.cpp`, `TargetDirectionEvent.cpp`, `VerifyPlayerTeamEvent.cpp`, `VoipOnOffEvent.cpp`,
  `VoipPlayerMuteEvent.cpp`

### Calls and targets go to their own side only

- **Retail:** `SpottedEvent` sends the target that a player has seen, and his calls for a medic, ammunition or repair, to everybody. A client
  shows those of its own side, but a modified one knows who has been seen, and by whom.
- **OpenBF2:** They go to the side of the sender, and to a demo that is being recorded. A target that lies on the ground still goes to all:
  everybody near hears the taunt.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** They show and play the same.
- **Source:** `Code/BF2/Game/GameEvents/SpottedEvent.cpp`

### No cries as a match is left

- **Retail:** Whoever leaves a match on his own computer hears every soldier on the map cry out at once. `Game::destroyAllPlayers` takes the players away one after the other, `destroyPlayer` kills each of them first
  (`killPlayer`, PE and ELF), and each death plays its sound.
- **OpenBF2:** Nobody cries while all of them are taken away. A player who leaves a match that goes on dies as ever.
- **Applies to:** Client and a client that hosts.
- **Source:** `Code/BF2/Game/Main/Game.cpp`, `Code/BF2/Sound/SoldierSound.cpp`

### The arrow of a spotted soldier

- **Retail:** A soldier who has been spotted has the picture on the map that his kit has for that, a dot with an arrow (`mini_Soldier`). The arrow always points up. `Bf2MenuMapNode::resolveTimedMarker` takes the turning of the mark
  away from whoever is on foot (BF2.exe `0x0077A9A0`), while a spotted vehicle, and a soldier whom the drone has found, turn as they do.
- **OpenBF2:** It points where he looks. A mod that has another picture for it, without that arrow, sees no difference.
- **Applies to:** Client, in a match on this computer and on a server of OpenBF2. On a server of the original game it is as there.
- **Source:** `Code/BF2/Menu/Bf2MenuMapNode.cpp`

### A place that a client sends is a number

- **Retail:** The places of artillery, a drone, a supply crate, a vehicle drop, the commander's camera and a squad order come from the packet as
  they are. Not-a-number and infinity pass every check of a map's edge, for each comparison with them is false.
- **OpenBF2:** The server drops an event with such a place.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** They send places on the map.
- **Source:** `Code/BF2/Game/Common/ClientEventRefusal.h`, `Code/BF2/Game/GameEvents/ArtilleryEvent.cpp`, `CommanderCamEvent.cpp`,
  `DropVehicleEvent.cpp`, `IssueSquadOrderEvent.cpp`, `SupplyDropEvent.cpp`, `UAVEvent.cpp`; `Code/Tests/client_packets.cpp`

### The search for a way out of a cluster ends at its last portal

- **Retail:** `ClusterNodeManager::getNeighbourOfNode` steps to the next portal and reads it before it checks that there is one. For the last
  cluster and the last kind of vehicle that record lies behind the table of portals. The result is thrown away, so this only ends the server
  when nothing is mapped there.
  `ClusterGraph::getCostBetweenClustersPortals` reads the entry before the pair when both portals are the same one, for the first pair the
  four bytes in front of the table.
- **OpenBF2:** It checks first. What would lie in front of the table counts as no way.
- **Seen:** With AddressSanitizer on Berezan_Island of AIX, 32 players, bots.
- **Applies to:** Server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIPathFinding/Cluster/ClusterNodeManager.cpp`

### The texts of a connection request end inside their fields

- **Retail:** `NetServer::handleConnectRequest` reads the password and the name of the mod into 32 bytes each, and makes strings of them up to
  the first zero. Without one in the packet the string goes on into the stack behind it. Anybody who can reach the port can send this, before
  he has connected.
- **OpenBF2:** Each field has a zero behind it.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes: they fill the rest of the field with zeros.
- **Source:** `Code/BF2/IO/Network/ProtocolLayer/NetServer.cpp`

### Nobody joins the squad of those who have none

- **Retail:** Squad 0 of a side is the list of its players without a squad. `JoinSquadEvent` lets a client join it like any other, and on a server
  with bots `Squad::addToSquad` then asks whether the leader is a bot. Squad 0 has no leader: any client ends the server with this one event.
- **OpenBF2:** The server drops the request, and `addToSquad` checks that there is a leader.
- **Seen:** With made-up packets against a server built with AddressSanitizer.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** They ask for squads 1 to 9. To be without a squad they send `LeaveSquadEvent`.
- **Source:** `Code/BF2/Game/GameEvents/JoinSquadEvent.cpp`, `Code/BF2/Game/GameLogic/SquadManager/Squad.cpp`

- **Source:** `Code/BF2/AI/AIDLL/AI/AIPathFinding/Cluster/ClusterNodeManager.cpp`, `ClusterGraph.cpp`

### A squad may look at a vehicle that has no record yet

- **Retail:** What a squad of bots does in one step asks for the record of what each member sits in, in some twenty places of `SquadMember`,
  `SquadCoordinator` and `SquadFormation`, and uses it without a check. Right after `admin.restartMap` a member may sit in something that has none
  for his side: the server reads a null record and ends. `SquadManager::shotsFired` does the same.
- **OpenBF2:** The step of a squad waits until each living member has his record. The place of a member without one counts as unknown.
- **Seen:** On GreatWall of AIX and Gulf_of_Oman of the base game, 16 players, once in some thirty games with restarts.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIBot/SquadCoordinator.cpp`, `SquadManager.cpp`, `SquadMember.cpp`

### A packet is read no further than it came

- **Retail:** A packet of game data states its own length in 16 bits. `SWConnection::getPacketPtrFromRecvQueue` takes it as it is: with 65535 in a
  packet of thirteen bytes the game reads 64 KB, over the other packets of the queue and, from its last slots, over what lies behind them. A
  packet that ends before its length takes the bytes that the slot held before. Whoever has got a connection can send this, before he has shown
  who he is; a server can send it to a client in the same way. `getPacketFromRecvQueue` limits the length by the sequence number of the packet
  instead of by what is left, and ends the process on an empty one.
- **OpenBF2:** The length ends where the packet ends. A packet without content is passed over.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes: the length that they state is the one that they send.
- **Source:** `Code/BF2/IO/Network/ProtocolLayer/SWConnection.cpp`, `Code/Tests/connection_queue.cpp`

### A client does not choose the kind of an event

- **Retail:** A client says why he leaves with a number, and `NetServer::handleDisconnect` queues that number as the kind of an event. With 1 the
  server takes him for a new connection and makes a second one over his own, which nothing frees; with 0 it reads a packet that is not there.
- **OpenBF2:** 0, 1 and 8 (an empty queue) are not queued. The connection closes as before, by the event that follows.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes: they leave with 13.
- **Source:** `Code/BF2/IO/Network/ProtocolLayer/NetServer.cpp`

### A mod without a strategy for its bots does not end the server

- **Retail:** `SAI::chooseStrategy` uses the active strategy of a side without a check, also when no strategy was loaded: the pointer is null and
  the process ends at the first strategic step of the map. A mod gets there when the files that its `AIDefaultStrategies.ai` runs are missing,
  for example those of another mod that is not installed.
- **OpenBF2:** The strategic steps are left out as long as there is no strategy, as for a map without strategic areas, and one line says so. The
  bots spawn, move and fight.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/AIStrategic/SAI.cpp`

### A script may take back what has just called it

- **Retail:** The Python host walks its lists while it calls the scripts, and a script may change them. A trigger that is destroyed in its own
  callback is read again after it was freed, when a second object enters or leaves it in the same step (`PythonHost::updateTriggers`,
  `updateTriggersFromObject`). A status handler that takes itself back leaves the walk on a freed node. A handler that registers another one for
  the same event moves the vector that is being walked. All three are ordinary things for the scripts of a mod to do.
- **OpenBF2:** What a script takes out of a list during a walk is marked, not called again, and removed when the walk is over. The handlers of an
  event are taken by number, and each function is held while it runs. One that is registered during the event is called in it too, as before.
- **Seen:** With a script that does all of this, against a server built with AddressSanitizer.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Python/PythonHost.cpp`

### An error that a script leaves behind hits nobody else

- **Retail:** Some functions of the module `host` return a value and set a Python error as well, for example `pers_gamespyStatsSendSnapshotFinal`
  with a text for a number. When such a call is the last thing that a script does, the error stays pending. The host clears it only behind a
  script that failed. The next one to call Python finds it: every timer that is read after it is thrown away, the update hook of the
  administration script is dropped, and the conversion of a player for the next event ends the process ("failed to convert IPlayer* to a python
  Player object").
- **OpenBF2:** The error is cleared behind each call of a script, before each step of the host and before a player is converted.
- **Seen:** With the original `bf2_w32ded.exe` 1.50 on Dalian_plant of AIX: from the first such error on, the timer of another script no longer
  runs. The rebuilt server ended at the next death of a player.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Python/PythonHost.cpp`

### A wrong call of a script gets an error

- **Retail:** Two functions of the module `host` end the process instead of raising an error: `pers_getStatsKeyVal` as long as no statistics were
  downloaded, which is always so on a server without ranks, and `pmgr_setScore` without its third argument.
- **OpenBF2:** The first raises the error that retail has for it ("there is no current persistence object downloaded"), the second an
  `IndexError`.
- **Seen:** With 32000 random calls of the 48 functions of the module against a server built with AddressSanitizer; the other 46 raise errors.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Python/PythonHost.cpp`

### A kit may name a thing that does not exist

- **Retail:** `findTemplateChildsOfType`, which collects the item containers of a kit, stops the process when one of them has no template: a
  breakpoint in `BF2.exe` and the dedicated server, `abort` on Linux. The spawn page and the check of an unlock ask for them.
- **OpenBF2:** The thing is left out of the kit, and one line names it.
- **Seen:** 19680321_Battle_of_Karameh_1 of the mod IDF, 16 players.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Objects/Game/Kit.cpp`

### The number of bots may change while they play

- **Retail:** Each behaviour has tables with one place for each bot, made for the number that `aiSettings.setMaxNBots` had when the level was
  loaded. Several run over their tables up to the number of now, whenever a bot changes his vehicle (`BBIdle::reset`). Raised from the console
  during a game, which is what players do to get more bots, the command writes behind the tables, and the server ends some seconds later.
- **OpenBF2:** The tables are made for at least 128 bots, or the number of the start when it is higher, and the behaviours keep to that. The
  number may go up and down during a game below it; above it the command takes the highest and says so.
- **Seen:** On 17 maps of 17 of the base game, 32 bots raised to 48.
- **Applies to:** Server, and a client that hosts; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIDLL/AI/Main/AISettings.cpp`

### The effects over the whole screen are drawn with antialiasing too

- **Retail:** With antialiasing the scene is copied to a target of one sample, and the effects over the whole screen are drawn there.
  The renderer takes the depth buffer away for that, but each pass of the FSQuadDrawer puts it back behind it (`RendDX9.dll`
  `0x100859F0`), with the 2 to 8 samples of the back buffer. The last draw of the gas mask (`0x1004E970`) and of the flash grenade
  (`0x10050AE0`), and the first of the glow (`0x1004EF80`), then have a target and a depth buffer that do not go together: Direct3D 9
  draws nothing and reports no error. Whoever turns antialiasing on is not blinded by a flash grenade.
- **OpenBF2:** The depth buffer is taken away for these three draws, which do not test it, and bound again behind them.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/RendDX9/PostProductionFrameWork.cpp` (`WithoutDepth`)

### A client looks at what an event of the server names

- **Retail:** Nine events of a server name an object, a player or a team, and the client takes for granted that it is there and of the
  kind that the event is about: `GrapplingHookContainerCreateEvent` (a rope, and a template that a mod may leave out), `ArtilleryEvent`
  (a seat with a gun), `StickyProjectileEvent` (a projectile, and a weapon in the hand of who threw it), `HandlePickupEvent` and
  `HandleDropEvent` (somebody who can carry a kit), `KilledByEvent` (a body with armor), `UnlockEvent` (a player), `CreatePlayerEvent` and
  `FixPlayerTeamEvent` (a team that there is, else an Error closes the game). For another object the client reads and writes in memory
  that is something else, or at address 0. The name in `CreatePlayerEvent` is read up to a terminator that the server need not send. Not
  every server means well. The same goes for numbers that the client takes as places in its tables of three teams and ten squads: the
  answer to a change of side, a leader's request to the commander, a player's team and squad, and the team of a flag. The packets have
  room for larger ones. For a soldier's pose, which has three bits and four values, `Soldier::getPoseCameraPosition` ends the game. So do `SoldierResponsePhysics::poseChangeTest` for
  one who asks to swim and `ScoreManager::getTeamScore`, which the HUD asks in every picture, for a player of no side. A state can also let the weapon of an empty seat fire, for which
  `FireComp::getProjectileOrigin` looks for the eyes of nobody, or one without a round, which ends the game in `AmmoComp::postFire`. The weapon
  that somebody in a seat holds is a place among those of the seat, up to the fourteenth, whether it has as many or not.
  A place or a speed that does not fit into the short forms goes over as three whole floats, which can be no numbers: a frame of an animation, the
  time of an emitter of particles and the bones of a body are worked out from them.
  A `CreateSpawnGroupEvent` with a network number that no spawn group has ends the game in `SpawnManager::getCreateSpawnGroup`.
  `GameClient::createKit` (`BF2.exe` `0x4D4090`) writes the unlock level of a `CreateKitEvent` at the place that it has in a kit, whatever
  the named template makes, or whatever object has the number already.
  `NametagManager::handleEvent` (`RendDX9.dll` `0x1012F05F`) takes the object of HUD event 60 for a soldier.
  `Soldier::disableCachedObject` ends the game when a soldier is taken away who still sits in a vehicle here, and `Kit::updateUnlockStatus`
  when a kit is that a soldier still carries.
  `GameClient::enterVehicle` (`0x4D6C00`) uses the free camera of a player who may have none.
- **OpenBF2:** Such an event is dropped; a new player has no team then, and his name ends with its 32 bytes. `MissileInitEvent` and
  `GrapplingHookCreateEvent` had looked before. A team or a flag stays as it was, and a squad that there cannot be is none. A pose, a zoom,
  a state of a weapon and a weapon that there is not are left out. Only who swims
  asks for that pose, and a player of no side has no tickets. A round of a weapon that
  nobody holds comes out of the weapon, not out of his eyes, and one from an empty magazine is not counted. For a place or a speed that is no number, or beyond ten thousand kilometres, there is
  what it is reckoned from. A player without a body who gets into a
  vehicle has the seat, and nobody is seen in it.
- **Applies to:** Client; for places and speeds also a server, which reads those of a client in the same way; all platforms.
- **Retail clients and servers:** They never send such an event, nor such a number.
- **Source:** `Code/BF2/Game/GameEvents/`, `Code/BF2/Game/GameLogic/Player.cpp`, `Code/BF2/Game/HudInformationLayer.cpp`, `Code/BF2/Game/Objects/Weapons/FireComponents/FireComp.cpp`,
  `Code/BF2/Game/Objects/Weapons/AmmoComponents/AmmoComp.cpp`, `Code/BF2/IO/Measure.h`, `Code/BF2/IO/BitStream.cpp`,
  `Code/BF2/Game/Common/GhostManager.cpp`, `Code/BF2/Animation/BoneAnimation/RagDoll.cpp`, `Code/Tests/bitstream_measures.cpp`,
  `Code/BF2/Game/Objects/Networkables/ControlPointNetworkable.cpp`, `SoldierNetworkable.cpp`, `PlayerControlObjectNetworkable.cpp`, `Code/BF2/Menu/BF2HudManagerGameLogicEvents.cpp`,
  `BF2HudManagerHudEvents.cpp`, `Bf2MenuMapNode.cpp`, `Code/BF2/Game/Objects/Game/PlayerControlObject.cpp`

### A ">" between quotes redirects nothing

- **Retail:** The console looks for the first `>` of a line that has a blank before it (`BF2.exe` `0x69ECF7`), and sends what the line answers to the
  file or variable behind it. It looks between quotes as well: `hudBuilder.setNodeShowIf "Speed > 10"` would be cut after `Speed`.
- **OpenBF2:** A `>` between two quotes is a letter like any other. `->` and `>` outside of quotes are as before.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/IO/Console/Console.cpp`

### A fault in a HUD file does not end the game

- **Retail:** Every complaint of `hudBuilder` is a message of the type error, and one of those ends the process: a part that is there twice, a parent
  that does not exist, a variable with a letter too few (`Failed setting variable (PrimaryAmo) on node: ...`, 98 places in `Bf2HudBuilder.cpp`).
  When the part of a `create` line could not be made, the lines after it would have been about the one before it. The listing of a group with `*`
  is made of such messages too.
- **OpenBF2:** The line is left out and the game goes on. `OpenBF2.log` has the file, the line, the shipped message and, for a variable, the name
  that looks like it. A variable that does not exist stands at nothing: a condition on it is false, a number 0, words empty. The lines after a
  part that could not be made are about no part. In `setNodeLogicShowVariable` an unknown name leaves the condition as it was, as shipped.
- **Seen:** With a HUD of Aix_Extended that has each of these mistakes; its own seven misspelt names, which the shipped command ignores without
  a word, are in the log now.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Menu/Bf2HudBuilder.cpp`, `Code/BF2/Menu/HudExtended/HudExtended.cpp`

### A text without a font does not end the game

- **Retail:** A text of the HUD that no `setTextNodeStyle` was about, or one with a font that does not exist, is drawn with the style that the System
  has for such a case, and that one has no font. Two things go wrong. `Style::prepareFont` (`BF2.exe` `0x00838610`) reads the name of the font without
  asking whether there is one, and so do the box to type in and the list. And the constructor (`BF2.exe` `0x00838CD0`) gives the font of the shadow no
  value at all: `Style::drawText` draws a shadow with whatever the memory held before. The game ends at the first picture that has the text. Everything
  else that is handed no font takes the first one that has been loaded.
- **OpenBF2:** These three do as the rest, and a style begins without a shadow: the text is drawn in the first font there is, as far as
  that one has its letters. `OpenBF2.log` names the line of the font that was not found.
- **Seen:** By the HUD space of the editor, with a font whose name was misspelt; then in a match, with a file that has one text of each kind.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/External/BFMeme/Style.cpp`, `Code/BF2/Menu/BfEditNode.cpp`, `Code/BF2/Menu/BfNewListBoxNode.cpp`

### An object with armour and without network info

- **Retail:** `ArmorGLComp::checkIfSpectacularHit` (`0x0821C7F0` in the Linux server) reads the network id of the object that is hit without
  asking whether it has one (slot 54 of the object). An object of a mod with `createComponent Armor` and without `setNetworkableInfo` ends the
  game as soon as a player, or a bot, hits it or something explodes beside it.
- **OpenBF2:** Such a hit is never a spectacular one. The object takes its damage like any other; without network info only the server knows of it,
  so a mod should still write `ObjectTemplate.setNetworkableInfo BasicInfo`, as the barrels and bridges of the base game do.
- **Seen:** A crate with armour in a level of Aix_Extended ended two games of two, both at the first explosion near it.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp`

### Alt by itself does not stop a game in a window

- **Retail:** `Window::wndProc` (`BF2.exe` `0x0058DF40`) keeps back `WM_SYSKEYDOWN` of F10, and `WM_SYSCOMMAND` of the screen saver and of the
  monitor. Everything else goes to `DefWindowProcA`, so with the game in a window Alt by itself, pressed and let go, becomes `SC_KEYMENU`: Windows
  waits for a choice from the menu of the window, and nothing of the game goes on until the next key or click.
- **OpenBF2:** `SC_KEYMENU` is kept back as well, but for Alt and the space bar, which still opens the menu of the window. The input script sends
  F10 as a keyboard does (`WM_SYSKEYDOWN`).
- **Seen:** A game in a window that stood still for two minutes, its main thread within `WM_SYSCOMMAND` in `DefWindowProcA`.
- **Applies to:** Client; Windows.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/Main/BF2Window.cpp`, `Code/BF2/Platform/Windows/WinInputScript.cpp`

### A level for bots without files for the AI

- **Retail:** The AI is made by a line of the level's own `AI/AI.ai` (`AIConsole::init`, `0x0038FA00` in `libaidll.so`). Whether this is a match with
  bots is asked of something else, the AI module as a whole (`IAIInstance::isInitialized`), and that one is ready before the level is read. For a
  level without that file the two do not agree: the beginning of the round asks an AI that is not there for its bots
  (`AIEventCourier::eventGameStart`, `0x00398950`), and the game ends. So does the first tick after it.
- **OpenBF2:** Where the level has no `AI/AI.ai` the AI module is shut down again, as at the end of a level, before anything of the level is made. The match
  goes on without bots.
- **Seen:** `fh2`, `cmp_battle_isle`, started from the command line with `+gameMode gpm_coop`: two dumps, one for each of the two places.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Game/GameLogic/GameLogic.cpp`

### A flag without a text is called by its key

- **Retail:** A flag has the key of a text for its name, `CPNAME_DP_SP32_crane`. Where no file of the game has that text, the key itself stands on the map of the HUD and in the
  messages about the flag (`BF2HudManager::getLocalizedString`, `0x0074EF30`). The layouts for a match against bots often ask for one that is not there.
- **OpenBF2:** The same flag in another layout of the level has the text most of the time, `CPNAME_DP_32_crane`: that one is taken. Without any, the part of the key that is its
  own, "Crane". The pages of the menu have done so before (`Game/FlagWords.cpp`).
- **Seen:** Dalian Plant of `Aix_Extended`, `gpm_coop` with 32 players: the key lay over the whole small map.
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Menu/BF2HudManager.cpp`, `Code/BF2/Game/FlagWords.cpp`

### A round begins with bots wanted and no AI

- **Retail:** What tells the AI of the events of the match (`AIEventListener`, made by `BFConsole::createSingletons`, `0x088803F0` in the Linux
  server) is there as soon as a level is loaded for bots. What it hands them to, `IAIEventCourier`, is only known to it once the AI has begun, and
  that does not happen for a layout that has no files for the AI. The listener asks whether it is there for one event, the reset of the world, and
  for none of the others: the game ends at the first one, the beginning of the round.
- **OpenBF2:** Without the courier the listener does nothing. The round goes on without bots.
- **Seen:** `fh2`, `cmp_battle_isle` started from the command line with `+gameMode gpm_coop`: `+loadLevel` opens the conquest layout, which has no
  strategic areas. The dump shows `AIEventCourier::eventGameStart` called on nothing, from `ServerGameLogic::setGameStatus`.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/AI/AIInterface/Main/AIEventListener.cpp`

### The trail of what comes from behind

- **Retail:** A source of smoke stops when its smoke has been out of the picture for 60 pictures: `add ecx, 3Ch`, `cmp`, `jae` in `RendDX9.dll`, at `0x101807B7`
  (sprites), `0x1018510A` (meshes), `0x1017BB94` (trails), `0x10182AEA` (sources of sources) and `0x1017E4E7` (flat sprites). What is asked is the box of the
  smoke that is there already, not the place of the source. A missile that comes from behind the camera leaves its first smoke behind, so it flies on without a
  trail until that smoke has gone, two to four seconds later. 60 pictures are 2 s at 30 a second and 0.4 s at 144.
- **OpenBF2:** The place of the source counts as well. The time is one second at any frame rate. What travels faster than 20 m/s and is within the reach of
  effects makes its smoke all the way, so that it hangs where the missile has been.
- **Applies to:** Client, all renderers.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Geom/ParticleSystem/ParticleSight.inl`, and `psmType0Emit` to `psmType4Emit`

### A fire that one turns back to

- **Retail:** What a source has missed while it was out of sight is made in one go when it is seen again: each particle is born and moved on in steps of a
  hundredth of a second, also those that have died in the meantime. A column of smoke that one had turned away from for a minute cost milliseconds in that picture.
- **OpenBF2:** What would have died already is left out. The picture is the same.
- **Applies to:** Client, all renderers.
- **Source:** `psmLongestLife` in `Code/BF2/Geom/ParticleSystem/ParticleSight.inl`

### What an effect throws goes through the ground

- **Retail:** A source of particles keeps ten planes to bounce on, one for each third of a second, and a particle collides with the one that there was when it was born
  (`RendDX9.dll` `0x1017F86B` to `0x1017F8DD`). The constructor fills them with the plane at height 0 (`0x1017FDDD` on), and the plane that the game gives goes only into an
  eleventh, which counts for the first third of a second. Sparks, clods and debris of an explosion that are still in the air by then fall through the ground.
- **OpenBF2:** The first plane that a source is given is the one from its start on. An effect that throws something and is given no plane by the game, which is every one but
  impacts and those of wheels, looks for the ground below it, up to 60 m, when it begins.
- **Applies to:** Client, all renderers.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `psmFloorFromTheStart` in `Code/BF2/Geom/ParticleSystem/ParticleSight.inl`; `effects::floorUnder` in `Code/BF2/Game/Effects/EffectRounds.cpp`

### Sparks that move in every picture

- **Retail:** Sprites and models of effects are moved on in whole steps of a hundredth of a second (`RendDX9.dll` `0x10180E4A` to `0x10180EA2`, sprites), and drawn
  where the last step has left them. At 165 pictures a second two of five show sparks and debris where they were in the picture before, and they go on in jerks.
- **OpenBF2:** They are drawn where they are by the time of the picture: the way of what is left of the time after the last step is added, in the picture alone.
- **Applies to:** Client, all renderers.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `psmBetweenSteps` in `Code/BF2/Geom/ParticleSystem/ParticleSight.inl`

### An animation that plays once

- **Retail:** `animationPlayOnce 1` spreads the pictures of a sprite over `timeToLive` (`RendDX9.dll` `0x10176013` to `0x1017602F`). A particle lives longer than that, by up to
  `randomTimeToLive`, and its animation begins again in what is left: smoke that has nearly gone is a fresh cloud once more.
- **OpenBF2:** The pictures are spread over the life of each particle, and the last one stays.
- **Applies to:** Client, all renderers.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `psmPicturesASecond` in `Code/BF2/Geom/ParticleSystem/ParticleSight.inl`

### Smoke that is missing in a fight

- **Retail:** The whole level shares 1000 sprites of smoke, dust and fire, 700 meshes and 600 pieces of trails with effects on High, 500 of each on Medium and
  300 on Low (the table at `0x10237DB8` in `RendDX9.dll`). When 85 % are in use every effect makes less, and when none is left a particle is not made at all: an
  explosion takes the smoke of another. Four large bombs of AIX are enough for that. Who plays with effects on Low sees through a smoke grenade first.
- **OpenBF2:** Eight times the room on High, four times below. Up to where the original had room the picture is the same. `openbf2.effects.room 1` gives back the
  original, before a level loads. The work for each particle is less at the same time (`openbf2.effects.fast`, from BF2CE).
- **Applies to:** Client, all renderers.
- **Source:** `psmTakeRoom` in `Code/BF2/Geom/ParticleSystem/ParticleSystemManager.cpp`, `ParticleRendererFast.inl`

### A client puts the last map away before it loads the next one

- **Retail:** A server ends a map with a `MapInfo` block that has no name, for which the client unloads
  the level, and then sends the block of the next map. When the second comes without the first,
  `GameClient::load` (`BF2.exe` `0x4D2E90`) tells the renderer and all others that a new level comes, and
  `GameLogic::load` then refuses because one is loaded. The meshes are gone by then, and the level that is
  unloaded after the refusal still uses them. Seen in this tree as a read of address 8 in
  `BundledMesh::getLodCount`, out of `DefaultZoomComp::reset`; not reproduced with a retail client.
- **OpenBF2:** `GameClient::load` unloads a level that is still loaded first.
- **Applies to:** Client; all platforms.
- **Retail servers:** They send the block without a name first, so nothing changes with them.
- **Source:** `Code/BF2/Game/GameClient/GameClient.cpp`

### A client reads the list of maps within its block

- **Retail:** `MapList::updateFromDataBlock` and its readers (Linux ia-32 server `0x08060650`, `0x08060710`) take the number of
  maps and the length of each name from the block that a server sends, and never look at the size of the block. A number or a
  length that is too large makes the client read, and keep as the name of a map, what lies behind the block in its memory. Seen
  in this tree as a read past the end of the heap; not reproduced with a retail client.
- **OpenBF2:** `BlockReader` reads up to the end of the block and no further; the list has the maps that are whole.
- **Applies to:** Client; all platforms.
- **Retail servers:** Their blocks are whole, so nothing changes with them.
- **Source:** `Code/BF2/Game/BlockReader.h`, `Code/BF2/Game/MapList.cpp`; `Code/Tests/map_list_block.cpp`

### The server browser believes no name or number that is too long

- **Retail:** A server answers a full query in several packets, and `SBServerParseQR2FullKeysSplit` of the GameSpy SDK writes the name of
  each player and team key, with its number, into 128 bytes on the stack without a look at its length. Its twin for an answer of one
  packet refuses more than 100. `ServerBrowser` (`BF2.exe` `0x4840A0`) then looks for as many players as the server says it has,
  and the menu stands still for a number of some billion. Shown with the SDK's source under AddressSanitizer; not reproduced with a retail
  client.
- **OpenBF2:** The parse ends at a key of 100 characters or more, and at most 256 players are looked for, besides the bots that are found.
- **Applies to:** Client; all platforms.
- **Retail servers:** Their keys have some ten characters and they have 64 players, so nothing changes with them.
- **Source:** `Code/BF2/External/GameSpy/serverbrowsing/sb_server.c`, `Code/BF2/Menu/ServerBrowser.cpp`; `Code/Tests/server_reply_runtime.c`

### A voice frame names no more channels than it holds

- **Retail:** A client may send a voice frame for several channel sets, whose numbers and count are at its end.
  `CVoipRouterInstance::HandlePacketVoiceFrameMultiChannelSet` (`BF2VoipServer.dll` `0x100092B0`) takes the count as it is, and reads and
  writes outside the packet buffer when the frame holds fewer; a 64-bit server can end by it. `ExtractServerSessionId` does not ask how
  long the packet is that it takes a session from either. Shown with the source of this tree; not reproduced with a retail server.
- **OpenBF2:** A frame that names more sets than it holds is dropped, as is one that has nothing left, and a session string has its 20 bytes.
- **Applies to:** Server; all platforms.
- **Retail clients:** Their frames hold the sets that they name, so nothing changes for them.
- **Source:** `Code/BF2/VoipServer/VoipRouter.cpp`, `Code/BF2/VoipServer/VoipServerInstance.cpp`; `Code/Tests/voip_router_frames.cpp`

### A client loads a map from its own folder of maps

- **Retail:** The `MapInfo` block of a server names a map and the folder that it lies in, and `GameClient::load` (`BF2.exe` `0x4D2E90`)
  loads it from there. Every server says `Levels/`, and the client goes by whatever it says.
- **OpenBF2:** The client takes its own folder, `GSLevelDirectory`, which is `Levels/` (`BF2Engine.cpp`).
- **Applies to:** Client; all platforms.
- **Retail servers:** Nothing changes with them.
- **Source:** `Code/BF2/Game/GameClient/GameClient.cpp`

### An end of a round that cannot be unpacked ends no game

- **Retail:** The block that a server sends at the end of a round holds a packed text. `EndOfRoundInfo::setFromDataBlock` (`BF2.exe`
  `0x5C0DF0`) allocates as much as the block says, up to four gigabytes twice, and traps (`0x5C0ED3`) when the text cannot be unpacked. The
  client is gone then, at the end of a round that it has played. Not reproduced with a retail client.
- **OpenBF2:** A text that is longer than its block, or than zlib can make of it, leaves the block unread; one that cannot be unpacked is
  empty. The round ends without its list.
- **Applies to:** Client; all platforms.
- **Retail servers:** Their texts can be unpacked, so nothing changes with them.
- **Source:** `Code/BF2/Game/EndOfRoundInfo.cpp`

### A voice comes from the computer of its player

- **Retail:** The voice server knows a player by the number of his voice session, which has 16 bits, and sends what he is to hear to the
  address that the last packet with that number came from (`CVoipRouterInstance::HandleIncomingPacket`, `BF2VoipServer.dll`
  `0x10009440`). Any other computer can say that number. The game server makes a string for the player's address before it tells the voice
  server of him (`VoipServerConnection::UpdatePlayerRouting`, `bf2_w32ded.exe` `0x54AB80`), and leaves it empty.
- **OpenBF2:** The game server tells the voice server in its own process from where each player plays (`VOIP::Homes`), and packets from another
  address are dropped. A player beside the server, with a private address, is taken from any, for his voice may come another way than his game.
  A voice server that runs by itself is told nothing and goes on as before.
- **Applies to:** Server; all platforms.
- **Retail clients:** Both of their connections come from the same address, so nothing changes for them.
- **Source:** `Code/BF2/VoipServer/VoipRouter.cpp`, `Code/BF2/Game/GameServer/VoipServerConnection.cpp`; `Code/Tests/voip_router_frames.cpp`

### A level without the file of its ground is flat

- **Retail:** `Heightmap::loadHeightData` and `loadMaterialData` (Linux ia-32 server `0x837E2B0` and after it) open the file that the
  script of a level names, and read from it without a look at whether it is there. A level that was copied under another name still
  names the files of the first one: server and client end while they load it, without a word. Seen in this tree as a read of address 0
  in `Heightmap::loadHeightData` at a change of map; not reproduced with a retail server.
- **OpenBF2:** The ground is flat, or has material 0, and one line of `OpenBF2.log` names the file that is not there. What a file that is too
  short does not hold is zero as well.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Physics/Heightmap.cpp`

### A name from elsewhere is no command

- **Retail:** The profile of a player is kept as scripts that the game runs when it starts, and the names in them are written as they came:
  that of a server (`GeneralSettings::getSettingsScript`, `BF2.exe` `0x4B5AC0`), of a server's demos (`LocalProfileManager::saveCurrentProfile`,
  `0x4A8A30`) and of its maps (`MapList::save`). A name with a quote loses its row; one with a line of its own is a command in the profile;
  one that is longer than a line of the console loses all settings after it. The list of banned players is a script as well
  (`BanList::storeBanList`), and the key hash in it is what the player says that it is. `GameServer::createPlayerWithValidName` accepts any
  character in a name, that the scripts of a server then put into commands.
- **OpenBF2:** Between quotes a name is one word of one line, at most 255 bytes (`scriptText`): a quote becomes an apostrophe and a control
  character a space. A key has letters and digits, or it is none. A player's name has no control characters.
- **Applies to:** Client and server; all platforms.
- **Retail clients:** What a server sends is as before. A player whose name has a control character sees a space there.
- **Source:** `Code/BF2/Core/ScriptText.h`, `Code/BF2/Game/GeneralSettings.cpp`, `Code/BF2/Game/LocalProfileManagerSelection.cpp`,
  `Code/BF2/Game/MapList.cpp`, `Code/BF2/Game/GameServer/BanList.cpp`, `Code/BF2/Game/GameServer/GameServer.cpp`; `Code/Tests/script_text.cpp`,
  `Code/Tests/general_settings_runtime.cpp`

## The inside of a vehicle ends with it

- **Retail:** The sound of the inside of a vehicle (`S_..._Ambient` of its seat) begins when the local player gets in and ends only when he gets out (`PlayerControlObject::setListenerEnvironment`, dedicated `0x594220`).
  Who has died in his seat, and whose vehicle `admin.restartMap` then takes away, never gets out: he hears it on foot in the next round, until he has been in another vehicle.
- **OpenBF2:** While nobody of this computer sits in anything, the sound engine has no such sound, no wind and nothing that dulls the rest (`BfSound::update`).
- **Applies to:** Client; all platforms.
- **Retail clients:** Nothing changes on the wire.
- **Source:** `Code/BF2/Sound/BfSound.cpp` (`isOutOfSeat`)

## The radar of an empty vehicle stays on the map

- **Retail:** A vehicle with a radar comes into the list of the map when a soldier gets into the seat that has it (`Soldier::enterVehicle`, `BF2.exe` `0x5ACADE`), and goes out of it when somebody gets out by that same
  seat (`0x5AB4E4`). Whoever dies in there, or has changed seats before, leaves it in the list: its circle and its beam stay on the map of his side, and go on marking whom they pass, with nobody in the vehicle.
- **OpenBF2:** `Bf2MenuMapNode` neither draws nor asks the radar of a vehicle without anybody in it; it is there again as soon as somebody sits in it.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/Bf2MenuMapNode.cpp` (`radarServed`)

## The end of a round does not hold the game up

- **Retail:** The screen at the end of a round is a Flash movie (`endOfRound.swf`) that loads the four pictures of the level behind it all at once (`SwiffRender::loadTexture`, `RendDX9.dll` `0x101B9C30`). Each is read
  and enlarged to the next power of two on the thread that draws, so the picture stands still at the end of every round, the longer the larger they are.
- **OpenBF2:** With our page of the end of a round the movie does not run at all. For a mod that keeps its own menu the enlarging of our D3DX, with Direct3D 12, goes along the rows and then down the columns: 1600 by 900
  took half a second and takes a fiftieth of one.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Menu/BetweenRoundsLogic.cpp`, `Code/BF2/Platform/Gfx/Metal/D3DXPixels.cpp` (`convertStretched`), `Code/Tests/d3dx_pixels.cpp`

## A line is taken back with the kind of kit that has fired it

- **Retail:** A line of the crossbow keeps the kind of the kit of who has fired it (`Zipline::init`, `bf2_w32ded.exe` `0x57DCCB`), and he takes it back with the key that drops things when he has a kit of that kind.
- **Reconstruction until now:** It kept the number of the line that he was hanging on, which is 0: only kits of the first kind (special forces) could take a line back.
- **Applies to:** Server; all platforms.
- **Source:** `Code/BF2/Game/Objects/Game/Zipline.cpp` (`Zipline::init`)

## A rope moves with every picture

- **Retail:** The rope of a grappling hook makes thirty steps a second (`GrapplingHookRope::m_frameRate`), and its links are drawn where the last one has left them. With more pictures than that it flies and swings in jerks.
- **OpenBF2:** Between two steps each link is drawn on the way from the one to the other. While no hook holds it, it is drawn without the folds in which its pieces lie when it leaves the hand. Where the rope is, who can
  climb it and what it hangs on do not change, and a dedicated server does nothing of it.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/Objects/Game/GrapplingHookRope.cpp` (`setRopeLinksTransformations`)

## Down a rope as fast on every computer

- **Retail:** Who slides down the rope of a grappling hook takes one step with every picture (`GrapplingHookRopeContainer::handleClimber`); on the way up the time of the picture counts. At thirty pictures a second he
  comes to six metres a second, at a hundred and fifty to thirty: he is at the bottom at once, and falls to his death where the rope ends in the air.
- **OpenBF2:** The step is that of thirty pictures a second, whatever the computer draws. A dedicated server, which has thirty, does as before.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/Objects/Game/GrapplingHookRopeContainer.cpp` (`handleClimber`)

## The links of a rope lie along it

- **Retail:** Each of the 52 links of the rope of a grappling hook is turned by three axes that are made at right angles from two: along the link and upwards. The call gives them the wrong way round
  (`RopeLink::setTransformation`, `bf2_w32ded.exe` `0x59EF8E`; the function at `0x689DF0` keeps the first one), so that the upward one stays and the one along the link is bent. Only a rope in the plane of the first two
  axes of the level looks right: any other one is a row of slanted sticks with gaps between them.
- **OpenBF2:** The axis along the link stays, and a link is as long as the piece of the rope that it stands for.
- **Applies to:** Client; all platforms.
- **Source:** `Code/BF2/Game/Objects/Game/RopeLink.cpp` (`setTransformation`)

## A ninth seat does not stop the game

- **Retail:** The key with which a bot changes to a seat is known for the first eight seats of a vehicle. For any other the AI raises the fatal error "No valid PcoId found at position", so that a co-op server ends as soon as it meets such a
  vehicle (`AITemplateUnit.cpp`, line 66 of the original).
- **OpenBF2:** The key of the first seat, as in the server of Project Reality.
- **Applies to:** Whoever runs the AI; all platforms.
- **Source:** `Code/BF2/AI/AIInterface/BFKnowledge/AITemplateUnit.cpp` (`pcoIdToPositionSelect`), from emilekm/OpenBF2 e8252e047

### An icon in the world that turns keeps its shape

- **Retail:** The icon of a soldier or a vehicle that `NameTagRenderer::drawIcons` turns (`IconRotation`) is right on a screen of 4:3 alone. `vsNametag_vehicleIcons` of the shipped `Nametag.fx` takes the shape of the screen out before it turns the icon and puts it back
  afterwards, with `fAspectComp = 4.0/3.0`; nothing ever sets that variable, which has no semantic, and the engine knows no parameter without one. At 16:9 an icon that is turned by a quarter is 1.33 times too wide and 0.75 times too high, and at 21:9 it is worse.
- **OpenBF2:** `fAspectComp` gets the width of the picture over its height before the icons are drawn. A mod whose shader has no such variable sees no difference.
- **Applies to:** Client.
- **Source:** `Code/BF2/Geom/NameTagRendererDraw.inl`, `Code/BF2/RendDX9/Effect.cpp`. Found by BF2CE (AndreasLauvhjell, `eb81f33d7`).

### A mate with magazines left is not short of them

- **Retail:** Who can give ammunition sees a red mark on the map beside each mate who runs short of it, from half of his magazines down. On another computer than that of the match the number is not known: the server tells of each man one thing alone, whether he
  has a magazine to spare, and `Player::forceSetRemoteClientAmmo` writes 2 for that and 1 for none. Two of eight is less than half, so everybody has the mark, however much he carries.
- **OpenBF2:** There 2 is what it means, enough, and only who has none to spare is marked. Where the match runs on the same computer the number is the true one and the rule is as it was.
- **Applies to:** Client on a server, of whoever's making.
- **Source:** `Code/BF2/Menu/Bf2MenuMapNode.cpp`. Found by BF2CE (AndreasLauvhjell, `73c6a6a90`).

### Who speaks keeps the mark of his post

- **Retail:** While a mate speaks, and for twelve seconds after it, `Bf2MenuMapNode::resolveTimedMarker` (BF2.exe `0x0077A9A0`) draws him with the picture that he had when that began, and without what he is: the star of the commander is gone whenever he says
  something, and who has just taken the lead of a squad, or lost it, keeps the badge of before.
- **OpenBF2:** For those of his own side the picture is that of the moment, as beside it on the map; the mark gives its colour and how long it lasts. Of an enemy whom somebody has spotted nothing more is told than before.
- **Applies to:** Client.
- **Source:** `Code/BF2/Menu/Bf2MenuMapNode.cpp`. Found by BF2CE (AndreasLauvhjell, `431399db5`, `073e693d1`).

### The click that gives up the post fires no shot

- **Retail:** *Resign* on the page of the commander puts him back behind his gun with the button of the mouse still down: he fires, and everybody around knows where he is.
- **OpenBF2:** The trigger counts again once the button has been up.
- **Applies to:** Client.
- **Source:** `Code/BF2/Menu/BF2HudManagerPlayerFilter.cpp`, `Code/BF2/Menu/BF2HudManagerCommander.cpp`. Found by BF2CE (AndreasLauvhjell, `f01a6a1be`).

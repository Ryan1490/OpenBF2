# Engine architecture

## Images and boundaries

The repository contains several images built from overlapping source sets. The root
`CMakeLists.txt` defines the engine and client manifests; the directory tree alone does
not determine what links into an image.

`DEDICATED=1` selects the dedicated engine. `DEDICATED=0` selects the client and client
DLL code. Every engine compilation force-includes `Core/BuildConfig.h`, which rejects a
missing image define. A runtime `isDedicated()` check still matters in the client image:
the retail client supports a dedicated mode, so a runtime branch cannot automatically be
replaced by conditional compilation.

The client uses separate renderer (`RendDX9`), sound (`BF2Audio`), movie (`SwiffPlayer`),
and Python (`dice_py`) components. Rebuilt renderer, sound, and movie plugins target the
rebuilt host's native ABI and share its dynamic CRT and release STL layout. Mixing these
plugins with the retail executable, or retail engine plugins with the rebuilt executable,
is unsupported. The AI side-DLL has its own manifest and build target.

This is an intentional policy change under [issue #7](https://github.com/B2BF/OpenBF2/issues/7),
`[CHOSEN, not recovered]`. Gameplay compatibility with retail clients and existing content
remains a requirement. The first removal pass retires compatibility plugin builds and
the `Memory.dll`/MSVCR71 heap adapters, and stages a rebuilt TextureAtlasBuilder with the
client. TextureAtlasBuilder retains its static CRT and legacy float formatting because
those choices preserve `.tai` output, independently of executable compatibility.

The VC7.1 container and string adapters (`vc71::*`, `Msvcr71Heap`) are removed. The renderer,
movie and audio plugins, the client and the editor hold this toolset's `std::string`,
`std::vector`, `std::map`, `std::set` and `std::list` directly, and pass them across the image
boundaries by reference or by value. Objects that embed them are sized with `sizeof` and
constructed in place; their `// +0xNN` comments keep the retail offsets as evidence only.
Container element types that no recovered code reads stay marked `[UNRESOLVED]`.
`RendDX9Abi/PluginAbi.h` enforces the shared contract: `/MD` and `_ITERATOR_DEBUG_LEVEL=0` in
every image. Recovered `__fastcall` factories are still published through stateless thunks.
Dedicated/non-x86 alternatives and unresolved native frontiers retain their existing behavior.

### Native x64 client

The client, its four DLLs and the editor also build as native x64 images
(`[CHOSEN, not recovered]`, [issue #7](https://github.com/B2BF/OpenBF2/issues/7)). The x86
images are unchanged and stay the fidelity reference. The rules that keep both correct:

- **Hand-built vtables.** Thunks are declared `RD9_THUNK name(void* self RD9_THUNK_EDX, ...)`
  and called directly as `name(obj RD9_THUNK_ARG, ...)` (`Code/RendDX9Abi/ThunkAbi.h`). On x86
  this is the `__fastcall` form with its dummy EDX parameter; on x64 the dummy is absent, because
  it would shift every later argument. Calls through raw function pointers use `__thiscall`
  pointer types without the dummy, which is the same ABI on x86 and correct on x64.
- **Raw slots.** A vtable slot named by its retail byte offset is indexed `offset / 4`, never
  `offset / sizeof(void*)`: MSVC keeps the slot order on x64.
- **Layouts.** Retail size and offset asserts are gated on `_M_IX86`. Where code reached a field by
  its retail byte offset, it now uses a named member, `offsetof`, or an accessor keyed by the
  retail offset that maps to the native field and stops with `[FRONTIER]` on an unmapped offset:
  `rendererTail*`, `rendererRenderSwitch` and the other Renderer accessors in
  `RendDX9/RendDX9Base.h`, `raShaderConstantsAt` for the shader-constants block
  (`RendDX9/RenderQueues.cpp`), and `Geom/ParticleSystem/ParticleRawLayout.h` for the particle
  descriptors, instances, pools and renderers.
- **Handles.** Values that carry a pointer are pointer-sized on x64 and keep `int` on x86: the meme
  font and texture handles (`FontHandle`/`TextureHandle` in `External/BFMeme/Object.h`), the HUD
  icon handles, and the SwiffPlayer render-capability argument (`intptr_t`).
- **Platform selection.** A `[PLATFORM]` choice between the PE and ELF behaviour is gated on
  `_MSC_VER` (Windows images), not `_M_IX86`; `_M_IX86` gates only x86 inline assembly and
  x86 layouts.

The Windows x64 client and dedicated server use the same native `aidll.dll`, built from
the AI manifest with the host's CRT and STL ABI (`[CHOSEN, not recovered]`,
[issue #11](https://github.com/kr4uzi/OpenBF2/issues/11)). The DLL exports only `initDll`
and `deinitDll` by name; x86 retail ordinals are not an x64 contract. The server's former
empty-name policy is retired. Windows link and runtime validation remain pending.
Other x64 client limitations are listed under [Native x64 client](building.md#native-x64-client).

SwiffPlayer's wrapper now contains only its native host paths; the retail-host conditional
arms have been removed under the same issue. The native ActionScript callback whitelist and
the `swiff-native-as-host` and `swiff-host-bodies` frontiers remain, along with the RW-88
callback/tracing, RW-89 crash-tracing, and RW-49 module-consolidation boundaries. `voipStopTest`
and the other VoIP rows reach the recovered voice client (Game/VoipClient, 2026-11-13); their
report-and-continue exception is retired. Its strings, player-stat records and
queued-mouse storage are std containers. This removal does not change movie formats or callback
behavior.

The four-component BitStream quaternion decoder uses BF2.exe's expression on every
client port; dedicated Windows and POSIX builds use their PE and ELF expressions.
The ELF spills scalar quotients to binary32 and divides components by a live root;
the PE retains quotients and multiplies by one reciprocal. Client quotients of
wide unsigned fields round directly to binary32, avoiding a binary64 midpoint
rounding before the binary32 result. Dedicated normal-angle
spills and three-component square ordering also differ. Matching BF2.exe bodies for
the normal and three-component readers remain unidentified, so their client text is
retained. `Platform/X87Compat.h` supplies the existing image precision selectors and
software square root. The device-free `bf2_bitstream_{native,soft,float,pe,pe_float}_check`
targets call the production readers and compare output bits with instruction oracles.
On x86 POSIX the oracles execute x87 operations at PC64, PC53 or PC24. Non-x87
POSIX hosts skip these instruction checks. MSVC runs the codec invariants and reports
the instruction comparison as skipped: its binary64 long double cannot reproduce
PC24 division of exact integer loads without an intermediate rounding.

## Source map

All engine paths below are relative to [Code/BF2](../Code/BF2/).

| Area | Responsibilities and starting points |
| --- | --- |
| `Game/Main/` | Process startup, `BF2`, `BF2Engine`, module assembly, and the main loop. |
| `Core/` | Class and singleton registration, interfaces, events, settings, platform services, and diagnostics. |
| `IO/Console/`, `IO/File/` | Console commands and scripts, filesystem access, archive mounting, and resource lookup. |
| `IO/Network/` | Sockets, packets, connection transport, and networkable descriptions. `ProtocolLayer/` holds `NetServer` and `SWConnection`. |
| `Game/GameServer/`, `Game/GameClient/` | Session ownership, connection handling, loading, and server/client update paths. |
| `Game/GameLogic/`, `Game/Python/` | Level loading, game rules, and the embedded Python interface. |
| `Game/Objects/`, `Scene/` | Object templates, live world objects, components, and world registration. |
| `Game/GameEvents/`, `Game/Common/` | Serialized game events, shared game state, and ghost replication. |
| `Physics/`, `Math/`, `Animation/` | Simulation, collision, transforms, skeletons, and animation. |
| `Geom/`, `RendDX9/`, `RendMisc/` | Geometry resources, terrain, rendering, and renderer support. |
| `Menu/`, `Sound/` | Client interface and audio integration. |
| `External/` | Upstream dependencies and their local integration notes. |

The [BFMeme component contracts](bfmeme-components.md) describe client UI descriptors,
comparison data, aligned text, effects and node behavior, including the inherited
Node virtual-interface boundaries and content-free validation limits.

[Code/Tools/BF2Editor](../Code/Tools/BF2Editor/) contains the editor application.
[Code/Tests](../Code/Tests/) contains focused fixtures and compile checks;
[Code/Build](../Code/Build/) contains build helpers and diagnostic harnesses.
These harnesses are scaffolding, not alternate production engine implementations.

The tool administrator's template reload, entry-point display and remaining archive
boundaries are documented in [Tool template administration](tool-template-administration.md).

The collision BSP has two distinct representations. Normal mesh loading and building use
`BspV8`; `BspBuilder` selects its original `build` algorithm, while the separately recovered
`build2` clips each triangle to the current node before evaluating split costs. Legacy
`BspNode` persistence consumes caller-owned face-reference and node pools. Its closest-face
query uses the box's major axis when dividing child bounds and stops at the first child
with a hit. The legacy builder's minimum size, face threshold and borrowed vertex vector
must be supplied before splitting; its constructor leaves those inputs unset.
Collision-mesh saving writes the original V8 byte format, including ASCII BSP-presence flags
and unchecked stream transfers. Legacy sphere/all-face walkers retain shared query context
and the original child dispatch. See [Collision persistence and query contracts](collision-persistence.md)
for the format, original entry points, reachability and content-free checks.

`GeomUtil` retains the original nonpositive-root filter in the sphere/edge polynomial and
the missing second length division in the projected-distance overload. The original
face/sphere helper only emits its unimplemented-operation error and returns false when
that diagnostic is filtered. Skeleton drawing queues cylinders, spheres and parent axes
through `DebugRenderer`; it requires a registered renderer even for an empty skeleton.
The `bf2_physics_geometry_check` and `bf2_physics_geometry_native_check` targets exercise
synthetic stream, geometry and renderer-queue fixtures, including the original ELF and
native static renderer slot orders. They do not validate gameplay or renderer output.

The [remaining server arithmetic inventory](tracks/bf2/server-arithmetic-remaining.csv)
scans both original ia-32 ELFs beyond the movement and weapon tables, including floating
loads/stores, comparisons and scalar SSE. `tools/tracks/server_arithmetic_remaining.py`
joins fresh symbol extents and disassembly to the two source ledgers and library call sites;
its [counts](tracks/bf2/server-arithmetic-counts.csv) separate area, structural class,
static frequency rating and library/compiler exclusions. Local PLT calls resolve to their
image's definitions. Frequency is an inferred upper rating over the direct caller graph;
cycles are visited once and a nearer load caller cannot hide a more distant tick dispatch.
For equal frequencies a recorded receiver/slot path takes priority over a name-based inference.
An uncalled function's own name does not establish its schedule, including when
that function is an ancestor in the caller search. The
[dispatch evidence](tracks/bf2/server-dispatch-frequency.csv) records 1,673
call/slot/table paths: nine are confirmed and 1,664 are possible by slot. A possible
path is an upper bound on frequency; it does not establish the receiver's dynamic
class or the selected override. The paths include the object update list, component updates,
collision callbacks, queued messages, object radius/modifier dispatch, damage-template getters
and console execution, formatting and range hooks. Console binding tables inherit the original
`ConsoleObjectBaseImpl::execute` pointer; its receiver and hidden-result frame provide
hook paths. These remain possible unless the receiver's complete class set is
established. The angle and speed modifier getters have compatible dedicated collision callers.
The physics-node manager's update, latency publication and post-frame slots have
pointer-flow evidence from `GameServer::simulateFrame` through its symbolized singleton
and the node list. The singleton name and observed field stores do not establish
every dynamic class that can be published. All eight node tables retain per-tick possibilities,
including floating bundles, springs, wings, point nodes and soldiers.
The main loop's `game` pointer and symbolized singleton loads provide further
possible manager, game-logic and physics-setting paths.
Unresolved virtual functions and their direct callees retain the frequency
`per tick candidate: virtual dispatch unresolved`. Allocated non-executable data
references, including unnamed callback tables, similarly establish
`per tick candidate: table dispatch unresolved`. Secondary vtable address points
restart slot numbering after their offset-to-top and RTTI header.
Function addresses materialized in instructions retain
`per tick candidate: callback dispatch unresolved`; a missing data-table reference
does not establish that such a callback is uncalled. Pointer-flow traces account
for hidden results, overwritten argument slots and register clobbers.
A candidate keeps the higher of its saved and computed frequency. A single
receiver path does not exclude hotter paths through another slot or callback.
`--frequency-only --dispatch-report <path>` lists every uncalled function's table
memberships and same-offset call candidates, including register-loaded slot calls;
matching an offset alone does not establish the receiver. Receiver resolution is
incomplete. The separate `frequency_certainty` column distinguishes inferred,
confirmed, possible-by-slot and retained unresolved ratings. The
[receiver inventory](tracks/bf2/server-dispatch-receivers.csv)
records every one of the 668 table memberships of the 305 candidates examined
after the console and object-update dispatch classification. Of these functions,
21 have a confirmed base-class slot target, 53 have only possible paths, and 231
remain unresolved. The 668 memberships comprise 26 confirmed, 181 possible and
461 unresolved entries. A confirmed membership has at least one confirmed call;
each listed call has its own certainty, and hotter possible paths remain upper
bounds. Each unresolved membership names its class, address point
and slot. Confirmation requires a symbol-typed member receiver or explicit pointer
parameter, tracked past hidden-result cleanup, and the identical target at that
slot in every compatible nonvirtual RTTI address point. Constructor pointer flow
also establishes the PostRemoteEvent helper's receiver after its vptr stores.
Typed field stores, singleton loads and pointer returns alone remain possible
paths because their complete dynamic class sets are not established. A colder
partial path cannot lower a saved rating. An unrated schedule is potentially
hotter than any rated partial path and therefore remains unrated. Shared AI
rows keep their separately maintained frequency evidence. Missing symbols and
inlined bodies cannot be inventoried as independent functions. The
[AI copies](tracks/bf2/server-arithmetic-ai-copies.csv) retain their own comparison evidence.
The serialization call at `0x0808FB8F` loads its receiver from the symbolized
`SmartPtr<GameEvent>` reference and matches `CreateObjectEvent::serialize` at
slot `+0x30`. Other compatible event tables have different targets, so this is
a possible path. Its caller schedule remains unestablished and the saved
candidate frequency is retained.
Native AI regulators preserve live errors, ratios, gains, non-popping control stores and
reused argument slots; helicopter acceleration retains its reciprocal through three stores.
Helicopter attitude, pitch limiting and strafing retain the live steering expressions;
reset entries store their forward dot once, and line/box intersections retain live quotients
with unordered rejection. Sprint throttle treats an unordered requested speed as zero.
`bf2_ai_control_arithmetic_check` compares the pure arithmetic with original x87 instruction
oracles in all four rounding modes. These checks do not exercise Bot/Information services,
the real timer, debug delivery, software extended arithmetic or gameplay.

Native dedicated object arithmetic keeps capture progress live after its float store,
including the unordered branch that updates the flag without raising a capture event.
Flag height, light flicker and proportional control preserve the ELF's intermediate
precision. Target expiry compares an exact unsigned tick with the stored deadline;
trigger intervals first narrow tick time to float. Axis quantization retains its
extended return through `PlayerAction::setAxis`, and an unordered axis becomes zero
through the shipped SSE integer conversion. Config parser results narrow with x87
rounding independently of SSE rounding; host parser value parity remains unverified.
Windows arithmetic remains image-specific.
Trigger radius checks retain the component differences through their non-popping
stores and keep the square root live. Periodic trigger tests store each timer
operand before their product, then compare the live velocity norm against the
movement threshold. Probability tests retain the ratio and elapsed product until
the `powf` arguments, and subtract its live result before the final float store.
`bf2_trigger_arithmetic_check` and its software-extended variant compare these
expressions against independent instruction sequences and the chosen library
value oracle in four matched x87/SSE rounding modes. The linked
`bf2_trigger_fixture_check` uses the existing object-tick culler environment in
three independent child processes; offline execution and populated callback
replay remain unverified. Config parsing uses an observable extended carrier so
the compiler preserves the x87 narrowing rather than folding it into an SSE
conversion. Software-extended height and smoothing consumers explicitly narrow
at their existing scalar boundaries; this compile repair does not certify their
uninspected arithmetic chains.
`bf2_object_tick_arithmetic_check` and `bf2_object_tick_soft_arithmetic_check` compare
independent x87 sequences in four matched x87/SSE rounding modes. The linked
`bf2_object_tick_fixture_check` uses independent child processes and the existing culler
environment; its offline sandbox execution remains pending. The inventory separately
marks `ControlPoint::getTimeUntilTakeOver` blocked on a native extended virtual-return
seam and the `IControlPoint` indirect receiver audit.
AI decision expressions also preserve live timer differences, inclination decay,
behaviour-weight association, skill scaling, navigation distances and helicopter yaw.
`DecisionArithmetic.h` keeps the ELF's explicit float stores before control-map
callbacks; the Windows expressions remain separate. Line and box selection retains
the original unordered branches. `bf2_ai_decision_arithmetic_check` compares independent
x87 instruction oracles for distance thresholds, skill and inclination in all four
rounding modes. `bf2_ai_decision_fixture_check` links a separate archive of the real AI
translation units, supplies test-only clock and registry boundaries, and runs each
object scenario in its own child process. Its required offline sandbox execution is
pending; compilation does not validate those assertions or object teardown.
Native x87 return carriers now retain urgency curves, mobile speed roots and aerial
altitude through their callers' inspected stores and comparisons. The engine and AI
share update-time and terrain-altitude carriers even when a client engine loads the
dedicated AI image. `[CHOSEN, not recovered]` `AIInterfaceReturn<Stored>` selects the
interface ABI independently of either image's arithmetic: non-MSVC x86/x86-64 with
a 64-bit-mantissa long double uses long double; MSVC, Apple arm64 and Linux AArch64
retain double for update time and float for altitude, including when the AI computes
with software extended. The build-wide `BF2_TEST_SOFT_EXTENDED` and
`BF2_TEST_CLIENT_FLOAT` switches retain those same stored carriers on x86.
The per-image arithmetic flags and client extended opt-in do not select the carrier.
Each implementation computes with its existing policy and converts at the return.
The client's `BFGameEffector::playSoundEffects` converts the carrier back to its
existing clock value type before budget arithmetic, so sharing the ABI does not
promote its binary64 addition; explicit native extended opt-in retains its old type.

The engine/AI signature and shared-layout audit also covers `IAITerrain::getSlope`,
`IAIPlayer::getFieldOfViewModifier` and
`IAIPathfindingSetup::IMapContainer::getMaxSlope`: these already use the independent
`AIExtendedReturn` carrier. No policy-dependent by-value parameter or shared record
member occurs in the engine/AI interfaces. `CoordinateScalar` returns in `Information`,
`IPIMobile`, `UrgeCurve`, `BotMemory` and `AerialHeightMap` stay internal to the AI image.
The math helpers are compiled separately into each image; AI exports restrict their
symbols to that image. `bf2_ai_interface_{client,dedicated}_{native,float,exact,soft}_check`
compiles an engine provider and dedicated AI caller separately and checks virtual timer,
altitude and slope returns, including signed zero, infinities and NaNs, without engine
services or devices. The soft targets require a compiler supporting `ExtendedFloat`.
This checks the ABI, not the recovered calculation bodies or bot gameplay.

Helicopter obstacle sampling retains direction products, the stored
quotient before integer truncation, live altitude selection and the final gain chain.
The native dedicated terrain surface selector retains height on ties and unordered comparisons.
`bf2_ai_live_returns_check` compares production urgency curves and sampling arithmetic
and clock budget predicates against independent x87 instructions in all four rounding modes. Its three-block
object fixture uses the decision fixture's registry setup and separate child processes;
offline sandbox execution remains pending. Typed collaborator replay entries are in
`Code/Tests/ai_live_returns/replay.cpp`. Mobile-root library fallbacks need rechecking
after the shared library-call replacement. No AI decision check establishes bot
gameplay or host maths-library return precision.

Native AI navigation retains the pitch-ring sum, progress timer differences, arrival
limits and squared position differences through their inspected stores and comparisons.
Height rejection and input maxima preserve the ELF's unordered branches. Sprint target
publication uses one sensing dispatch. Car steering and throttle and fixed-wing terrain
sampling retain their non-library intermediates. Car and plane velocity norms use the existing
inline-root helper, with the squared inputs live and the root stored before its consumers.
Side probes and accumulated path distances preserve their live products, differences and roots;
portal optimization preserves its live margins and interpolation and its unordered selections.
Car and tank movement entries retain the stored normalization root, live timer comparison,
turn-factor chain and distinct approach-factor stores. Tank steering retains the live scaled-angle
sign, target-speed comparison and signed-square throttle response. The four medium-detail
rotation helpers (ELF `002BA300`, `002BB280`, `002BD0B0`, `002BDF90`, instruction-identical)
store the cosine at once and carry the live sine through both products to the output stores.
Mouse look and fallback mouse aim preserve the live normalization sum/root and the separate
binary32 zero-test copy; unordered comparisons reach the root. Mouse aim's live angle producer
still requires comparison after its library-call replacement.
`bf2_ai_navigation_arithmetic_check` compares independent x87 instruction sequences in four
rounding modes, including aliased rotation output. Its separately linked replay archive
exposes typed production calls. The three-scenario object fixture uses the decision fixture's
registry setup and a child process per scenario; failures report the ELF address and both values,
and the parent collects every scenario's result. Timer-read assertions exclude constructor setup.
`bf2_ai_steering_arithmetic_check` compares the navigation and vehicle expression subsets against
independent x87 sequences in four rounding modes. `bf2_ai_steering_replay` exposes typed calls to
the navigation, movement and mouse entries; its fixture checks empty-navigation, missing-equipment
or plug-in refusals and completed-look flags. Both object fixtures still require offline sandbox execution.
These checks do not establish bot gameplay, arbitrary collaborator behavior or maths-library
equivalence.

Obstacle-direction updates retain live component differences through squared distances,
the distinct stored and live normalization tests, and one reciprocal through both output
stores. The avoidance dot takes the straight path at or above its threshold and on unordered
comparisons. Obstacle clearance stores the first two heading-dot stages, tests the live final
sum for sign, then uses its float copy for projection. Perpendicular distances and the sphere
intersection roots remain live until their consumers. Boat reset stores its Y/X/Z speed dot
once before releasing inputs. `bf2_ai_move_direction_arithmetic_check` compares these selected
expressions with independent original x87 instructions in four rounding modes. Its separate
replay archive and seven-process object fixture cover cached/straight/zero directions, avoidance,
boat input reset, populated front/back obstacle projection and manager replacement by an
equipment callback. Each function's initial equipment lookup retains the manager captured before
that callback. Offline fixture execution,
library-result integration, exception flags and gameplay remain unverified; these rows stay
open in the arithmetic inventory.

The dedicated movement arithmetic inventory's [file set](tracks/bf2/physics-arithmetic-files.csv),
[instruction counts](tracks/bf2/physics-arithmetic-selection.csv) and
[comparison states](tracks/bf2/physics-arithmetic.csv) cover 4,290 attributed ia-32 ELF functions
in 124 files, including 613 candidates: 470 corrected, 129 marked equal or equal by structure,
seven marked not run on the server, one with server reachability unproven and six not inspected.
The Physics and Math rows have all been inspected. Terrain ray setup retains live transformed
endpoints through direct slope divisions; swept-sphere queries preserve each partial-sum spill,
live endpoint, face-pass translation store and finite-edge normalization boundary. The legacy
split-plane search rejects unordered final bounds. Coordinate and box selection helpers match
both ELF images without another image arm. Existing sphere/capsule debug-renderer omissions,
unreviewed library-result spill chains and full object/service replay remain separate limitations;
the numeric geometry and Math checks establish their selected synthetic paths only.
Selection includes compare/select/sign instructions,
including scalar SSE comparisons, Math, ladders, wind, simple objects, bundles, ragdolls and
networkable state quantisation (group 11); group 1 contains the 24 per-node/soldier tick paths.
The dedicated ELF constructs and updates ragdolls through `Soldier::enableRagDoll`
(`0x081B6976`, `0x081B6D7D`) and `RagDollTemplate::updateInstances` (`0x08340534`).
Local `objdump` stack-flow triage classifies 123 candidates as isolated binary32 operations
and 490 as chains or conservative full-comparison candidates; triage does not prove source
equivalence. Regenerate with `tools/tracks/physics_arithmetic.py --binary <original-ia32-ELF>`
and `--triage-table docs/tracks/bf2/physics-arithmetic.csv`. A corrected row must name its
live-result callees and their comparison states. The native dedicated combined terrain
height/normal queries and critically damped smoother use extended return carriers through
their callers' observed stores; client and Windows declarations retain float returns.
Native dedicated drag, clamps, soldier
integration, matrix products and basis construction preserve live registers, explicit stores,
alias ordering and unordered selections; client and Windows arms retain their text. Dedicated
Math functions present in both the server and AI ELF must be compared against both images;
their table notes record `aidll_address` and `aidll verdict`. Basis normalization has distinct
image-specific spill points, selected by `BF2_IMAGE_AIDLL`; the two Math check targets exercise
both patterns. The [replay contracts](tracks/bf2/retail-seams.csv)
expose raw motion, underwater/rotational state, tuning, force settings and node-absent follow.
`bf2_per_tick_arithmetic_check` checks numeric subsets against x87 instruction oracles without
engine services. `bf2_soldier_resolution_arithmetic_check` covers terrain contact, soldier
resolution and rotation carriers, including four rounding modes. Full node replay requires
the offline sandbox. Signalling-NaN copy quieting,
native libm, arbitrary floating-return overrides and software extended square root remain
limitations. `SimpleObjectTemplate::setPhysicsNodeComponent` still differs in repeated interface
queries; neither compile success nor these fixtures establishes production movement or gameplay.
Force moments retain live lever arms and cross products through angular accumulation, with each
function's stored or live epsilon test. Contact means retain the ELF's count conversions, callback
reloads and unordered selections. Separate point-response, mesh-response and spring access archives
expose contact records, suspension fields and TU-local tuning without replacing production bodies;
they link before the engine archive. Engine angle maps retain their doubled-angle/pi/division order,
wing lift retains distinct live and stored direction dots, and floating-template serialization emits
unordered differences. Object-radius and local-water callees are compared with their live consumers;
the radius returns its stored cache and water returns a stored grid sample. Native nonvirtual
scalar returns retain the extended result through their consumers; most virtual APIs keep binary32
declarations with exact-class native carriers where required, while terrain queries use their
native dedicated carrier throughout the interface. Arbitrary virtual overrides and
formatting and library entries outside the fixed value policy remain unverified.

Vehicle attachment and collision comparisons retain live suspension force, rotor coast, wing flap,
buoyancy, culler and rotational-point slide arithmetic through the observed stores. Vehicle raw
access and serializer NaN assertions extend the existing access fixture; the rotor/flap numeric
subsets pass independent x87 instruction cases. Full service replay remains pending. The contact
friction body and three drivetrain update bodies now retain the ELF's live wheel forces,
clutch/heat comparisons, binary64 brake thresholds and thrust chains. Scalar terrain interpolation
and its world/cluster forwarding preserve the existing extended carrier into landing-gear clearance;
its scalar query is distinct from the combined height/normal carrier. Full vehicle replay is pending.
Group-10 inspection follows a direct ELF caller schedule recorded in `server_order`,
`server_frequency` and `elf_callers`; this is an inferred inspection priority, not a runtime profile.
The general group has 242 corrected rows and 52 marked equal or equal by structure for their
documented dedicated inputs, seven marked not run on the server, one with server reachability
unproven and 26 functions not inspected. Pure Math and
rope-midpoint subsets have instruction-derived numeric cases; these do not establish whole-object
replay or gameplay. Material serialization
and damage fallback match stored-value structure, with host formatting and arbitrary overrides
unverified. A native drag companion now carries the live scalar result into buoyancy without
changing the ordinary float interface.

Dedicated slab, sphere, local-containment, plane, matrix and quaternion queries retain the
ELF's live intermediates, selective stores, unordered branches and alias-sensitive publication.
The two Math image checks replay complete instruction blocks and directed rejection cases;
negated stores retain FCHS before narrowing under directed rounding. Terrain split queries expose
their stored slopes through the terrain fixture, and legacy BSP partition/sphere/capsule cases
use real owned trees and the original shared context. The AI projectile pass test consumes
`distXZSqr` directly across the maximum-height store; binary64 repetition can misclassify the
threshold. Signed-angle wrappers preserve the native extended return. Host libm excess returns,
other scalar-return ABIs, signalling-NaN payloads and full service/gameplay replay remain unverified.

Terrain boundaries compute position plus or minus the scaled half-size and preserve their
native dedicated scalar return through the caller's observed float or double store. Square
queries retain grid callback order and live corner arithmetic; Phong normals preserve their
selective slope stores. BSP construction, partition and closest-face queries retain live
classification, normalization and split tolerances. Sphere, capsule, line and triangle helpers
preserve their observed comparison and output order, including unordered refusals. Frustum
corner transforms, plane-box overlap and triangle-box wrapper bounds have image-derived
numeric cases in both Math checks; the AI frustum copy has the same instruction pattern.
The terrain and latency access cases compile but still require offline sandbox replay.

Three-plane intersection retains both images' live cross products, scaled offsets, numerator
sums and reciprocal until its three result stores; dependent planes still divide by zero.
The dedicated and AI Math checks each compare 40,000 complete instruction cases in four
rounding modes. Ragdoll forward normalization stores the signed `length-1` difference before
clearing its sign; reversing that subtraction can select a different path under directed
rounding. Slab near-value updates retain an unordered first-axis value. The complete AI planar
distance, magnitude and signed-angle caller audit records each live comparison, copied store,
root consumer and return-forwarding boundary in the test table; navigation narrows the signed
angle before clearing its sign. Numeric cases remain separate from real-object replay, which
needs the offline sandbox. Arithmetic-table regeneration rejects malformed CSV rows before opening the
output for writing, preserving the inventory when a note contains an unquoted comma.

BSP query setup, copied face normals, polygon clipping and mesh box unions retain their live
norms, selective stores and unordered selections. Planar line intersections preserve the live
denominator across aliased output stores; polygon tests retain their distinct 2D live-normal and
3D stored-normal patterns in both ELF images. Terrain sector walks and ray clipping retain live
coordinates, material queries store only after world subtraction and scaling, and min/max queries
convert unsigned samples exactly before scaling. Latency history interpolation retains its stored
blend and live position arithmetic; editable height forwarding uses the existing terrain return
carrier. Instruction-derived numeric checks and owned replay fixtures cover these boundaries;
full service replay, unreviewed library-result spill chains and gameplay remain separate validation requirements.

The native dedicated heightmap ray retains the ELF's stored X midpoint and live Z midpoint,
unordered traversal branches, scaled-Y argument reuse and triangle-specific normal spills.
Horizontal-first diagonal traversal saves Z to float before the split and recursive calls.
Both triangle planes use the endpoint relative to the same `(cellX+1,h10,cellZ)` vertex.
The signed plane distance is tested live, then reloaded from its float publication for the
segment comparison and division. The dedicated leaf reads unsigned byte/word heights directly;
it does not call the scalar or combined height-query interfaces or their extended return carriers.
`bf2_soldier_arithmetic_check` includes numeric subsets and a complete relocated leaf instruction
oracle. `bf2_heightmap_ray_fixture_check` uses the existing terrain fixture with an owned grid
and real traversal; its offline execution remains pending. The local-coordinate caller's slope
setup and coordinate arithmetic remain a separate uninspected arithmetic-table row.

`bf2_root_fallback_check` and `bf2_soft_root_fallback_check` check unordered FSQRT before
the library argument is narrowed: a live negative below half a float/double subnormal can
become negative zero for SQRTF/SQRT. Existing per-file float fallback wrappers already make
that narrowing. The shared software primitive classifies negative arguments before its
integer square root, so such inputs take the exceptional spills in `rootAcross`, terrain
normalization, response limits, soldier pose/ray and zipline helpers. Native x87 uses FSQRT
directly rather than risking a host SQRTL call before the intended fallback. The
wrappers retain their negative-zero/NaN scalar results. The software primitive
itself now returns NaN for an underflowing negative instead of negative zero, raises invalid,
and permits the fallback's retained-value spills; the numeric check supplies that argument
directly to `rootAcross`. A finite sum of squares cannot produce this negative input.
The software root uses an exact integer radicand and remainder to round once to
binary80, including directed rounding and the extended exponent range. Narrowing
raises overflow/inexact and gradual-underflow exceptions. `bf2_extended_float_check`
compares roots and scalar stores with native x87 in four matched rounding modes;
the x87 denormal-operand status bit has no portable `<cfenv>` equivalent. Original
glibc libm excess returns remain unverified.

The editable terrain fill reads the truncated height/scale quotient from the reused argument slot
for both byte and word grids; the byte regression case is 300/2 -> 0x96. Movement replay can
observe line-rotation degrees/axis while retaining the Math body, set both supported template
floaters, and answer LOD-1 bounds, gravity and wind through typed fixtures. Saved-position
FLD/FST quieting in PointPhysicsNode::postFrameUpdate remains recorded with the integrator
copy limitations. ResponsePhysics::solveImpulse retains live contact arithmetic and wheel
projections, unordered weights, scratch-store exceptions and effect-field reloads across callbacks.
Its contact arithmetic matches one million relocated ELF-instruction cases, two exception cases
and three scalar cases; full service replay and host SQRTF fallback width remain unverified.

Terrain face, triangle and Phong normals retain their distinct live norms and stored unit tests.
Water-pyramid quantization increments only samples with a nonzero low byte, preserving exact byte-unit
heights; water baking retains the live ray-step difference. Cluster rays preserve clipping, vertical
terrain/water selection and segment traversal. Editable brushes, edge blending and stitching retain
their distinct callback stores, live loop increments and integer conversion behavior. Mesh ray queries
publish the BSP point before copying the normal, including aliased outputs; capsule queries instead
reload stored rotation before translation. The Math image checks compare complete box-edge, spatial-line
and OBB instructions in four rounding modes; the raw triangle SAT has a separate server instruction
oracle. The OBB grow scratch stores do not affect the original bounds used for its centres. Camera-ray
queries keep their fixed 34-ray sequence; discarded scratch arithmetic has no result consumer. Terrain
and mesh replay cases require the offline sandbox to execute; host stream formatting, SQRTF excess
returns, signalling-NaN copies, discarded scratch FP status and production gameplay remain unverified.

Mesh collision, terrain response, wheel friction and effect timers retain live products,
explicit stores, unordered expiry and callback reloads. Engine-template curves and car-engine
returns are compared with wheel consumers; exact native engine classes keep live returns at
that boundary without changing virtual signatures. `bf2_response_arithmetic_check` compares
100,000 friction and 100,000 wheel cases with relocated ELF instructions and checks directed
slope, projection, tree-vertex and engine-curve cases. The response seam exposes engine curves,
feedback and friction tuning. The access check initializes the real node/object services before
constructing probes and uses engine destruction for stack objects. Full collision replay,
optional debug geometry, arbitrary floating-return overrides and signalling-NaN copy quieting
remain unverified; numeric checks and strict links do not establish collision gameplay.

Engine control arithmetic retains live accumulator, timer, intensity, differential RPM and
feedback expressions, with explicit stores across virtual calls. Wing lift uses the Y/X/Z final
dot, preserves the recorded `asinf` return during replay, and stays extended through the neutral
wrapper and physics consumers. Wing delay truncates before adding the integer tick. Replay access
provides fixed-parent state, engine controls, wing tick/matrix state, a real template/object/mesh
graph for inverse inertia, and point-contact collision/water/wake/impulse observers. The access
check keeps an event manager alive for heightmap-cluster construction and teardown; full service
replay still requires the offline sandbox. Numeric checks cover expression subsets only.

The physics-module manager selectors release and clear the previous singleton before
calling the class factory; a failed replacement leaves it null. Object intersection
helpers retain the original LOD selection: object-versus-object rays count LOD-2 vertices
but fetch vertices and query collisions at LOD 1. A direct geometry-cache hit can publish
its owning object; the fallback IObject query leaves that optional output untouched.

PlayerScoreData's vehicle-count setter replaces a previous count, while the two bullet
setters add to it with 16-bit wrap. Quat::lerp uses only the vector components to select
the second quaternion's sign, permits extrapolation and does not normalize its result.
`bf2_game_helpers_check` checks these score and quaternion contracts with synthetic data;
it does not initialize a game or load content.

The [dedicated helper contracts](dedicated-helper-contracts.md) describe the animation
enumeration, world clocks, binary serialization refusals, hierarchy filters and dormant
diagnostics, including the original kit-serialization abort and remaining type boundaries.

`PlayerScoreData::addVehicleDestroyed` inserts one for a new template ID and increments
existing counts modulo 65536 (dedicated ELF `0x080FA3C0`). Animation short names are
independent string values: strip through the last forward slash, then truncate at the
first lowercase `.baf` (`0x083343C0`). `BoneAnimation::getBonePose` preserves its outputs
when unloaded or when the bone is absent. A loaded query updates the shared frame cache
even when the bone is absent; successful queries interpolate translation without the
epsilon shortcut or root jitter used by `getValue` (`0x083391C0`). Single-bone application
(`0x08338E30`) keeps the translation epsilon shortcut, omits root jitter and leaves
absent bones untouched after updating the frame cache. Its final integer argument is unused.
`Skeleton::setRelativeBoneTransform` (`0x08339960`) replaces rotation at weights of
one or greater and otherwise uses quaternion slerp, including for unordered weights.
Null position preserves translation; supplied positions interpolate without clamping
negative weights. The ELF keeps the X translation product extended while reloading
the Y and Z products from float stores. The native POSIX arithmetic uses `bf2x87`.

epsilon shortcut or root jitter used by `getValue` (`0x083391C0`).
`Skeleton::setRelativeBoneTransform` (`0x08339960`) replaces local rotation at weights
at least one and otherwise uses spherical interpolation. Translation is preserved
when no position is supplied; smaller weights interpolate or extrapolate a supplied
position without clamping. The separate `BoneAnimation::applyOnSkeletonBone` caller
remains declaration-only.

The unused wreck-effect selector returns an exact nonpositive state or falls back to zero;
positive states select the smallest key at least as large as the request (`0x0821AD50`).
The [object arithmetic and snapshot contracts](shape-numeric-contracts.md) describe
integer destroyable baselines, collision-ring remainders, area-point signed zeros,
reload-progress sequencing and rope force components, including the PE/ELF differences.
The dedicated `PlayerAction::print` is empty (`0x08088870`). Dedicated TargetObject nametag
helpers emit the original Error diagnostics rather than calling the nametag interface:
addition first filters the local player's vehicle template and watched target type,
while removal reports unconditionally (`0x081C0BE0`, `0x081C0D30`; Windows dedicated
`0x0058A920`, `0x0058A9F0`). Filtered diagnostics return; emitted diagnostics abort.
These seven exported helpers have no observed callers in the original dedicated image.
`bf2_game_animation_helpers_check` exercises synthetic samples, local bone application,
translation preservation, unclamped weights and asymmetric product rounding, map selection,
name extraction, the empty printer and the dedicated diagnostic branches without game startup.
It does not establish client nametag counterparts, rendering or playable behavior.

The AI template, plug-in and weapon-template managers enumerate only templates with a
recorded defining console file. Their file queries append case-sensitive, sorted unique
names; their template queries append in pointer-map order. Defining-file lookup requires
an existing entry. These are the dedicated ELF's `0x8424550..0x8424738`,
`0x8426570..0x8426758` and `0x8428620..0x8428808` methods.

`FrequencyManager` builds ten update bands in reverse tick order and retains existing
inner-vector contents when resizing its output (ELF `0x8306490`). `TrueRandom` uses the
process C-library random stream, initializes it with wall-clock time on first use, and
skips sampling for probabilities at or below `0.00001` (`0x83AF610..0x83AF777`).
`MD5String` stores sixteen digest bytes; its shipped less/greater comparisons test for
any smaller/larger byte, so they must not be used as an ordered-container comparator
(`0x83C5120..0x83C5232`). Digest calculation uses the engine's C++ `MD5Update`,
`MD5Final`, `MD5Transform`, `MD5Encode` and `MD5Decode` in `Core/MD5String.cpp`
(`0x083C5240..0x083C5BEA`), derived from the RSA Data Security, Inc. MD5
Message-Digest Algorithm. Unlike the GameSpy C copy, finalization does not wipe
the context and transformation does not zero its temporary words.

`BinTreeCuller` also has a separate iterative leaf collector with fixed traversal scratch
and no predicator test (`0x8304D90`). Its dedicated save/load methods perform no I/O
(`0x8305870..0x83058CA`). `bf2_ai_cull_utils_check` exercises these methods, template-file
bookkeeping, frequency scheduling, random-stream consumption and digest values without
game startup or content. It does not establish a production caller for the unused helpers
or validate Windows behavior.

## From startup to a running server

The production entry in `Game/Main/BF2.cpp` creates `BF2`, calls `init`, runs `BF2::run`
until it returns false, then destroys the application. `BF2Engine` owns engine startup,
command-line settings, the main loop, and shutdown. `Core/Module` and `ClassManager`
provide registered factories and named singletons used during assembly.

`ClassManager` derives from the canonical `IClassManager` in `Core/ClassManager.h`;
rebuilt plugins include that same declaration through `PluginAbi.h`. Its `IBase`
quartet precedes a real virtual destructor and the registry methods. The native
Itanium table has 27 slots; MSVC has one destructor slot instead of two. The vtable
audit pins the ELF order independently of the shared declaration and checks all
three `createInstance` overloads. The retained plugin pointer form of `getClassID`
forwards to the reference-taking virtual method.

The [sampled-curve and registry contracts](sampled-curves-and-registry-lifetime.md)
describe authored tail generation, its engine and effect users, singleton ownership,
and the explicit engine-destruction paths.

For a dedicated session, `BF2::init` reaches `BF2Engine::startGame`, which assembles the
game and invokes `GameServer::startServer`. The server constructs and initializes its
`NetServer` before selecting and validating a map. A no-bot session still opens a real
network listener.

The selected map reaches `GameServer::loadPath`, then `GameLogic::load`. Loading mounts
content, executes the level's console scripts, initializes game-mode Python, and publishes
world state through the engine's event and object systems. The order is observable: script
commands refer to registered types and resources, while synchronous load events can invoke
other subsystems before loading returns.

On a client, `GameLogic::beginLoadStats` publishes the loading flag, fades main-menu
or between-rounds music through `MusicPlayer`, and releases the old menu before
posting the loading-screen events (BF2.exe `0x4EC030`). Only runtime dedicated mode
sets the callback interval to 1/30 second; a client keeps the configured interval
(initially 0.5 seconds). The client load callback yields with `System::sleep(0)`
and services `BF2::handleInGameWinMessages` when the application exists. That method
keeps each platform's event pump and quit handling. Process working-set housekeeping
remains the `loadcallback-client-preamble` frontier.

The dedicated loading callback suppresses repeated whole-percent reports using its
function-local `prevPercent` (`0x080D2CF0`, comparison `0x080D2D3F`). Its initial
value is -1, stored as `FFFFFFFF` in ELF `.data` at `0x089866CC`, so a first zero
percent callback reports `Loaded 0%`. It retains the last value across loading phases.
`bf2_load_progress_check` invokes the production callback with synthetic progress state
and observes diagnostics, including first zero, duplicate suppression and completion.
It does not start a game or exercise the client preamble.

Successful demo playback disables HUD paint and update through
`BF2HudManager::setPaint(false)` (BF2.exe `0x40653A`). A lightmap worker accepts a
nonnull player's spawn-group selection without posting a gameplay request
(`0x4E1C42`); ordinary clients retain the normal request path.

`BF2::run` delegates each iteration to `BF2Engine::mainLoop`. Timing supplies the server's
simulation step count and timestep; `GameServer::update` coordinates connection work,
simulation, events, and outgoing state. Loading also pumps a special update path, so seeing
an update call alone does not prove that normal simulation ran.

Shutdown includes game unloading, owner and reference release, listener shutdown, and
receive-thread completion. A successful startup test therefore also checks clean shutdown,
immediate port reuse, and reload. Record the configuration and paths exercised with every
test result; the presence of these methods does not establish runtime coverage.

## Server file and loading helpers

`AsyncMultiStream` queues reads and writes before starting, then runs them serially through
`IAsyncStream`. It retains the backing stream and completion tokens. Completed operations keep
their tokens until restart or destruction. `start()` returns true for a nonempty batch even when
the first operation cannot start; `wait()` always returns false. The manager unregisters batches
without deleting them and returns false from `endMultiStream`, including successful removal.
These are the Linux server's behaviors at `0x0847E9F0`–`0x0847F0A0`.

`Tokenizer` is present in both the Linux server and the Windows renderer. Numeric readers consume
separate sign tokens; the float reader also consumes a following decimal point and fraction token.
The native dedicated 64-bit reader reports unsupported conversion with a fatal diagnostic;
the client and Windows dedicated arm uses `_atoi64`. `Crc32` uses the non-reflected
`0x04C11DB7` polynomial with initial and final XOR
`0xFFFFFFFF`; its file reader consumes a byte before testing the remaining count. Its recovered
implementation is compiled only on POSIX. The original ELF entry points are `0x084395F0`,
`0x084397E0`, `0x084398D0` and `0x08434DC0`–`0x08434F60`.

Compiled-console replay trusts record lengths and read results, retains the fixed buffer, and
executes every tag other than `W` as a command (`0x08451C40`). Merge-directory lookup emits the
original fatal diagnostic before its legacy search (`0x08488710`).
On Linux, `FileManager::createMiniDumpDirectory` returns an empty wide path without creating a
directory (`0x08488D10`). The literal is shared with `makeWide`'s wide-string constructor call.

`bf2_server_helpers_check` exercises numeric parsing, CRC vectors, filename and file-mode formatting,
load-report formatting, and async sequencing and ownership with synthetic completion tokens.
It does not load game content or start a server.

## Radio spam accounting

The radio and chat allowance belongs to each `Player`. Submission charges ordinary
radio messages; `AUTO_` kit use messages bypass that charge. The server relay compares
the low byte of the player ID with `0xFF` before charging: the hosted human has ID 255
and shares the submission counter, while remote players have a separate server counter.
Preserve this byte comparison on native ports. Comparing the full integer with `-1`
charges the host again and charges it for bypassed and bot-generated server messages.
The original checks are BF2.exe `0x4C8E8B`–`0x4C8E9D`, Windows dedicated
`0x445F2B`–`0x445F3D` and Linux ia-32 `0x080AEBCB`–`0x080AEBE4`.

The medic's automatic `get_up` line after a successful revive is charged as in retail:
at the host submission (BF2.exe `0x4E1381`–`0x4E1393`), at the client's submission through
HUD event 51 (`0x75A7E0`–`0x75A7FA`), and at the server relay under the player-ID rule
above. HUD event 51 carries the message name in 32 bytes followed by the channel at
offset `0x20`. A blocked player's revive line is refused; the local human receives
`spam` on channel 14 and `HUD_HUD_MENU_CHAT_SPAM_MESSAGE`, with the host notice skipped
on a dedicated server. This line is distinct from the defibrillator's bypassed
`AUTO_MOODGP_usingshockpaddles` use message. The
[AI radio fix](retail-fixes.md#ai-radio-messages-consume-one-allowance) keeps AI from-player
messages charged once at relay. The limiter resets the entire interval
window, rather than removing one message at a time. Windows images retain the double
world-clock result during comparisons; the Linux dedicated image rounds each read to
float. World time is in seconds. `Code/Tests/radio_spam_runtime.py --engine-build
<build-directory> --output <check-directory>` uses the completed macOS client and
dedicated objects to check submission, remote HUD dispatch, relay, clock boundaries
and kit use without starting a game or opening devices or sockets. It compiles the
successful-revive notification branch from source into the fixture; health changes,
revive eligibility and production gameplay are not exercised.

## Client diagnostic and value helpers

Client template console setters retain their emitted member calls. Window-size
and wing-position setters take three float words by value; animated UV limits and
camera sun colour take references. The latter two preserve the integer copy of
the first component, x87 loads of the other components, and load-before-store
ordering. `IObject`'s client transform helpers choose relative virtual accessors
when a parent exists and absolute accessors otherwise; footstep effects use the
same setter helper.

The emitter's scaled-vector helper prefills the destination from its first input
before reading the second input. It retains the first input's y/z values and the
separate float stores of the second input's scaled y/z values. This also defines
its behavior when the destination aliases either input. Four-vector interpolation
evaluates `(1-t)*self + t*other` for every component, including at t=0 and t=1,
without clamping. Both arithmetic helpers use the existing x87 numeric policy.
The content-free client value-helper check compares their results against the
original instruction sequences at PC24 and checks template stores and virtual
dispatch. It does not establish particle rendering or footstep gameplay coverage.

The camera-spring console setters and the idle trigger's range setter likewise
retain their member calls. Their first components are integer copies; later
components pass through x87 loads and stores, including signalling-NaN quieting.
The idle range setter also reloads the minimum into the countdown. The dedicated
console paths keep their existing field stores. `bf2_camera_spring_setters_check`
checks the six spring setters, signed zero, NaN payloads and self aliasing without
starting the client or playing sound.

The client key/value helpers keep the original lookup's case folding and
whitespace rules, and the integer reader's mutually exclusive sign/hex prefixes
and wrapping arithmetic. The integer reader sign-extends bytes before its table
lookup: bytes `80..EF` read the preceding image data as digit 2. The recovered
helper models those values without an out-of-bounds array access. The integer
transform check includes lookup and numeric-reader cases; this does not exercise
the online-service callers of these helpers.

The BFMeme text helpers are separate client functions. Narrow comparisons use
unsigned bytes and return exactly minus one, zero or one. Byte copies proceed in
four-byte groups and then individual bytes; they retain that forward-copy behavior
when ranges overlap. The wide-length helper accepts null. Their names and placement
beside `Data` are inferred; native wide storage follows the existing menu port
policy, and serialized text still uses the stream's UTF-16 conversion.

Client interaction state keeps its two-float layout. Its constructor copies the
current word before optionally sign-encoding the target, and replacing the current
value preserves the old sign-encoded flag. `Vec2` equality is exact, while the
separate shipped inequality uses the sum of component differences and epsilon.
The tests retain that inconsistency and the two comparisons' distinct NaN behavior.
The tracked engine's friction helper returns an unrounded quotient through the
existing x87 numeric policy. Steering multiplies before storing its speed limit,
then queries friction again after the virtual physics query when acceleration is
needed. The helper fixture checks its signed divisor and retained return precision;
it does not exercise a vehicle's steering lifecycle.

The menu `System` retains its nonvirtual pointer-event and registry-removal
wrappers. Each pointer event reloads the current Pointer before entering the
shared null/enabled guard; registry removal passes the System and Object to the
registry's virtual method without adding null checks. Editing-node focus changes,
`Ref2System` input repeats, and object-path reassignment use those member calls.
The content-free check covers argument forwarding, null/disabled Pointers and
callee Boolean results; it does not exercise interactive menu input.

The client memory-info report (`Core/Module.cpp`, BF2.exe `0x0068CF71`) borrows
the `DebugTextDrawer` singleton and queues process-memory, FPU-count and Final
heap-version lines. It preserves the shipped reset-before-read FPU behavior and
repeated wall-clock call (System slot +0x18, not the cached exact-time slot +0x14).
Retail rounds the clock quotient and deadline addition at 24-bit x87 precision before
the double store. The tree's System returns a full double, so the comparison and addend
retain more precision. MSVC x64 also retains binary64 arithmetic on this branch until
the separate client binary32 policy change merges. The report's name and placement are inferred.
`Memory/Status.h` shares the pure Final-build status text with
the standalone Memory image; the client does not reconnect its allocator to that
DLL. Retail's only caller of the toggle is shutdown at `0x0068CF28`, with false;
there is no reachable enable path in the shipped image. The dormant enable arm registers the listener with the frame event manager and
posts its first report immediately. While enabled, the listener schedules another
report for the next update; disabling unregisters it before clearing the flag.
Module shutdown disables it before unregistering console objects. A content-free
console fixture supplies the drawer, clock and frame manager to check reports,
repeated enable/disable and queued-event cancellation without a renderer.

The authentication hierarchy retains its data-free `Authenticator` base. Its pure
virtual destructor has a complete body in both original images; deleting through
the derived interface still invokes that base body. The primary virtual order and
the concrete class's data members stay the same.

The owner's 2026-12-02 [plain-arithmetic decision](reconstruction-choices.md#plain-arithmetic)
omits the client's scrambled-value support on every platform. The isolated EA
online service client and its key/value helpers count as outside-library code.
The unused `Core/IntegerTransform` and `Core/KeyValueBuffer` implementations and
their combined test have been removed.
The client-only vector setters on `SimpleObjectTemplate`, `ParticleTemplate` and `RotationalBundleTemplate`
load y/z through the existing x87 policy and copy x as bits. Their console bindings
call those members, preserving signaling-NaN quieting and self-aliasing behavior.
The camera's nose/chase setters take vectors by value and copy all three words.
Their console executors first quiet x/y through x87 and copy z as bits, as do
the mask, window-size, wing-offset and projectile-start value setters.
The [48 executor/accessor pairs](tracks/client/executor-copies.csv) record each
inspected argument-copy pattern from BF2.exe. The fixture invokes the real
generated executor hooks with typed signalling-NaN arguments.
The separate console chase getter loads all three components through x87. Camera
rendering retains its direct field-read bridge. The content-free console fixture
checks these distinctions using the original instruction addresses as expectations.
`PlayerControlObjectTemplate` uses the same integer-x/x87-y split for its four
regulation pairs, while its alternate-exit getter loads all three vector components
through x87. These console paths call the recovered members.
`GameInput`'s client Boolean reader retains the signed upper bound, low-byte shift
count and the MSVC 64-bit shift helper's refusal of counts at least 64; mapped
inputs 64..73 therefore read false. The HUD game-input filter calls that member.
`AITemplateControlInfo`'s client proportional/derivative readers likewise retain
their member calls from both the console and `AIObjectControlInfo`, including
the x87 load's signaling-NaN quieting without changing the stored coefficient.
The MD5 block at BF2.exe `0x004DA4A0` belongs to the PunkBuster SDK (RSA-derived
MD5): its associated initializer `0x004DADC0` adds seed multiples 11, 71, 37 and 97
to the standard four state words and stores the bit count before them.

The client's `seatInformation` console registration preserves the two
separate objects registered at `0x0084B53A` and `0x0084B550`, sharing
execute `0x00528EC9` but retaining separate argument storage/converters. Their
activity check resolves the current player-control-object template; direct execution
copies the three arguments before resolving it again, without a null check.
Both paths call the same class-querying helper (`0x0071D140`); its implementation
query is part of retail behavior, as in the dedicated PE and ELF helpers.

The folded GameSpy authentication callbacks at BF2.exe `0x0066C570` preserve the
shipped numeric statuses: authenticated is zero, absent/empty error text is three,
the case-insensitive disabled-key message is four, and any other nonempty error
is two. The symbolized ELF callbacks `0x080BF250` and `0x080BF2C0` agree. These
numbers differ from what the tree's inferred enum names suggest; callback checks
verify the numbers and context forwarding without contacting an online service.

`Player::_setVehicle` reloads the free-camera weak target after calling its virtual
`isObjectDestroyed`, before passing the target to `enterVehicle`. The callback can
replace or clear that target. This ordering applies to both game images, including
the dedicated path (ELF `0x080EBA80`, client PE `0x004FDCD4`, dedicated PE `0x00474E04`).

`Debug::~Debug` folds Assert2 to Assert and Error2 to Error before the callback,
retains the assert/error filters, and terminates only an emitted fatal report.
Windows executes the retail breakpoint followed by the volatile null write of
`0x7306B` (client PE `0x00455181`/`0x00455182`, dedicated PE
`0x00439029`/`0x0043902A`). macOS and Linux retain `abort()` as in the ELF tail.
The callback fixture exits at the breakpoint seam; a separate structure check
verifies the write without executing either fault.

The bot scheduler's completed iterator uses the defined marker described in
[Completed bot schedule](reconstruction-choices.md#completed-bot-schedule).
The marker lies outside the five update types; completion still performs the
shipped five rotations and leaves their order unchanged.

## Debugger detection at startup

`[CHOSEN, not recovered]` `Core/SystemInfo.cpp` returns false from
`PosixSystemInfo::getIsDebuggerInstalled` on every platform, retaining the Linux server's
answer (ia-32 ELF `0x083D2C80`) on Windows too. Retail Windows (`BF2.exe` `0x004C47A0`,
`bf2_w32ded.exe` `0x00442990`) reads `SOFTWARE\Dice`'s `forceNoDebugger` override
(`BF2.exe` `0x004C47C8`, `0x004C47E5`, `0x004C4809`), tests the Visual Studio 7.0/7.1
Visual C++ registry keys (`0x004C48DE`, `0x004C4900`), and reads AeDebug's `Debugger`
value (`0x004C4922`, `0x004C4945`, `0x004C4967`). It excludes commands containing
`drwtsn32` or `drwatson` (`0x004C4992`, `0x004C49B8`) and returns a Boolean
(`0x004C4A14`). This queries debugger registrations.

When retail would report a registered debugger, OpenBF2 still takes the no-debugger
startup choices: `BF2Engine::init` clears `hack-ignore-asserts` to `0` for non-dedicated
clients, and the Windows `bf2WinMain` wrapper in `Game/Main/BF2.cpp` keeps its SEH
crash-dump scope unless `+seh 0` is supplied. Retail's true answer skips that flag reset
and bypasses the SEH scope. Dedicated mode queries the answer without resetting the flag.

## Squad asset requests

Asset requests travel through `IssueSquadOrderEvent` (24), order type 2, to
`SquadManager::issueRequest`. After storing and broadcasting the request, a squad with a
leader and initialized AI posts ECAI/15: the complete `SquadOrder`, team, squad and first
point. `AIEventListener` forwards artillery, UAV, vehicle-drop and supply requests to the
strategic AI. The leader's ECHud/30 notification follows locally, except that a remote
co-op leader receives a `PostRemoteEvent`. With no active AI, only leader ID 255 uses local
delivery. An assigned commander's ECHud/29 notification follows the leader's notification.
This ordering is shared by client and dedicated images (`BF2.exe` 0x4E60F0, dedicated PE
0x45E710, Linux x86 ELF 0x0811DAE0).

The retail asset-authorization rule still compares the sender's low byte with the full
commander ID. The AI's local sender -1 becomes 255 and fails against an empty commander
slot (-1). Restoring request delivery therefore restores AI handling and HUD feedback,
but does not authorize assets without a commander. The AI rearms UAV requests for 30 seconds
and other requests for 60 seconds, queues cooldown refusals for 2–5 seconds later, requires
surviving artillery, and suspends automatic handling while a human commands the team.

After configuring a macOS build, run
`python3 Code/Tests/commander_requests_runtime.py out/build/<directory>` for headless checks
with both image defines. The fixture executes production request, listener, courier, policy
and asset-event code with synthetic squads, transport, clock and asset observers; it does
not start a game or validate asset creation in a level.

## Client audio defaults

`[CHOSEN, not recovered]` New profiles and an explicit restore of audio defaults use
provider `hardware` and quality `High` on every platform. The rounded physical-memory
check retains `Low` below 768 MB. Software, Low and Medium remain selectable, and loading
an existing `Audio.con` preserves explicit software, hardware and creative choices.
An [empty provider](retail-fixes.md#empty-provider-no-longer-silences-later-starts)
uses the default before comparing records. A failed first open cannot save the
empty startup marker. Writing settings never marks that open as successful.
The [full-width memory read](retail-fixes.md#new-profiles-get-the-audio-quality-the-memory-check-intended)
is a retail fix; preferring hardware and High is a separate port policy. Software with
Low or Medium can lose single-fire weapon sounds on macOS; hardware with High avoids
that path. No profile syntax, provider index, quality row or network contract changes.

Retail `BF2.exe` 1.50 x86 `0x4B0C10` assigns `software` and selects Low/Medium around
768 MB (`0x4B0C3F` calls the memory helper; `0x4B0C44` compares). Its apply helper
`0x4B1420` maps hardware to BF2Audio provider 1 without EAX or 2 with EAX, both requesting
`DirectSound3D`. BF2Audio builds its provider table at `0x100112A0`; `OpenALProvider::open`
at `0x100118F0` loads `BF2OpenAL.dll` and passes that device name to `alcOpenDevice`
at `0x10011A49`. A failed open closes the provider and returns error 4; it does not try
software. `BfSoundEngine::openProvider` (`0x10005B70`) clears the active provider on
failure, and `initialize` (`0x10006FA0`) returns that error. The settings wrapper
`0x4B1750` retries the previous record (`0x4B179B`) and restarts music (`0x4B17AF`),
then returns the original failure. Before the first successful apply, the constructor
(`0x4B1B20`) leaves the current provider empty with EAX enabled: name lookup
(`0x4B1240`) returns -1, plus EAX gives index 0 into `{6, 0, 1, 2, 3, 4}`
(`0x8A3538`). Retrying that record therefore opens software row 6 at the current quality
(now High on normal-memory machines). A successful retry clears status but still returns
the original failure and leaves the requested settings pending. After a successful apply,
failure instead retries the previously applied provider and quality. These are shared
recovered paths.

The native OpenAL backends already select a working default output when no physical
hardware acceleration is available:

| Platform | Hardware device selection |
| --- | --- |
| macOS | Non-system rows load the bundled OpenAL Soft with CoreAudio and pass null to select its default output; upstream's `DirectSound*` aliases are Windows-only. The two System OpenAL rows load no library and are refused. |
| Windows | The [bundled OpenAL Soft 1.25.2](ci-releases.md#openal-soft-in-the-windows-clients) treats `DirectSound3D`, `DirectSound` and `MMSYSTEM` as default-device aliases in [`alcOpenDevice`](https://github.com/kcat/openal-soft/blob/1.25.2/alc/alc.cpp#L2770-L2798). It mixes in software without requiring a hardware sound card. |
| Linux | `OpenALProvider::open` passes null to the bundled, patched EAX-enabled OpenAL Soft (`libopenal.so.1`) for non-system rows, selecting the native default output (issue #36). |

All client packages use the same pinned OpenAL Soft and EAX patch set
([build and load contract](ci-releases.md#openal-soft-in-every-client)). POSIX loaders use
absolute paths: beside the executable first, then `../Frameworks/libopenal.1.dylib` on macOS
or `../lib/libopenal.so.1` on Linux. They do not fall back to an installed library or Apple's
framework for non-system rows. On macOS and Linux the two System OpenAL rows load no library
and are refused, even with a system library installed or `allow-any-system-openal` enabled.
They do not gain UltraHigh from the bundle. Windows retains its system-library lookup and EAX 5 test.
A developer build must stage the library too; absence follows the existing provider
load-failure path. EAX GUID and property blocks have fixed-width fields on every native port;
LP64 `long` is not compatible with the EAX API's 32-bit integers.

No additional software retry is needed on these backends: the hardware and software rows
open the same output, and the initial-apply path already retries software. Missing libraries,
absent output devices and context failures still report initialization failure; changing
the provider label cannot supply an absent device.
EAX detection is optional for the hardware row, so lack of EAX does not refuse it. High
is valid for every provider: `applyRecord` maps it to engine quality 0 and 32 voices;
BF2Audio loads samples at 44100 Hz. Only UltraHigh requires creative and is downgraded
to High on other providers. High is never downgraded.

`Code/Tests/audio_settings_runtime.cpp` checks the memory guard, exact saved lines,
existing software/Low/Medium settings, and High on every provider through the real
settings owner and typed sound observers. It also checks an initial hardware-open failure
followed by a successful software retry, retaining High and the wrapper's original result.
Run its `.cmd` runner on Windows (x86 by default, pass `x64` for the native client), or
`sh Code/Tests/audio_settings_runtime.sh <build-directory>` on macOS x86_64.
This fixture opens no audio device.

Set `BF2_AUDIO_TRACE=1` before starting the client to trace settings comparison,
empty-provider repair, each initialization result and the software or previous
provider retry to standard error. BF2Audio reports DirectSound enumeration on
Windows and the OpenAL stage, including context creation and activation errors.
Read `engine stage=ready` to confirm initialization. The wrapper can succeed
without opening anything if settings are unchanged. The startup trace adds no
per-frame work and writes no device names.

## Client menu fonts

The main, pause and between-rounds Flash menus use a centered 4:3 viewport.
The menu renderer clears unused pixels to black, and the player translates pointer
coordinates into the same rectangle. The selected display mode still supplies
the full backbuffer for the game world and its HUD.
At a font scale other than 1 (any menu width but 800 and 1024, such as 1066 on a
1280x800 panel), RendDX9 keeps the shipped glyph layout and line measurement but puts
each glyph quad on a whole pixel by rounding its own scaled origin to nearest, with
half-pixel ties toward positive infinity. Every origin stays within half a device pixel
of its shipped layout position, independent of run length, word boundaries and later
glyphs; adjacent spacing changes by less than one pixel. Whole-number scales preserve
the exact layout origins. Retail scales the font-unit positions to fractional pixels
(`GeomMisc/FontSystem/GlyphPixelSnap.h`).
See [issue #45](https://github.com/kr4uzi/OpenBF2/issues/45).

The rebuilt clients automatically draw menu text at the output resolution. When a
bitmap font is enlarged, RendDX9 matches its shipped atlas against glyph outlines
from the loaded SWF movies. A match supplies a higher-resolution texture with the
original glyph positions, advances and kerning. Unmatched fonts and glyphs retain
their bitmap appearance. The spawn and commander HUD font pages use the same matcher.
SwiffPlayer and RendDX9 exchange outlines through the engine's named singleton
registry, which also works when Windows loads the two plugins as separate DLLs.
SWF curve precision follows the ratio of output pixels to movie pixels.
A menu font whose best fit is weak (error above 0.05) is fitted again when another movie
loads, and a better fit replaces its texture. Which typefaces are available depends on the
order the movies load in: through the main menu, `DynamicText_13` first fitted TradeGothic
(error 0.096). A start straight into the loading screen fits Helvetica Condensed Bold
(error 0.011).
See [issue #42](https://github.com/kr4uzi/OpenBF2/issues/42).

## Client display modes and HiDPI UI

The host display-mode carrier embeds `renddx9abi::DisplayModeRecord`. Its assignment
operator follows BF2.exe `0x004547F0`: three words and the bpp byte, then two range
assignments, leaving padding untouched and returning the receiver. The native STL
representation remains `[CHOSEN, not recovered]` under
[issue #7](https://github.com/kr4uzi/OpenBF2/issues/7). Embedding the record aligns
its start to the native STL boundary, changing the scalar field offsets; both rebuilt producers and consumers
use the shared definition. This does not establish a retail STL layout or DLL ABI.

`[CHOSEN, not recovered]` policy shared by the rebuilt clients
(`RendMisc/DisplayModePolicy.h`, `Menu/MenuViewport.h`):

- A new profile's resolution uses the preferred mode, the same rule on every
  platform: the largest listed mode that fits the desktop. Windows and Linux list
  pixel sizes; macOS lists GUI-usable logical point sizes, capped at the largest
  HiDPI logical size when present. New Apple-silicon profiles therefore find and
  select their desktop point size (1470x956 on an M2 at that desktop setting),
  instead of its 2940x1912 backing size. When none fits, the rule selects a listed
  whole multiple of the desktop, otherwise the smallest larger mode. On macOS and Linux a
  fullscreen start without `+szx/+szy`, and the engine's own default sizes (the
  presets' 800x600 and 1024x768, the empty profile's 800x600@60Hz), take the same
  mode when the display does not list them. Windowed starts and explicit
  `+szx/+szy` keep their size.
- Any other profile resolution the display does not list runs as the closest listed
  mode ([issue #4](https://github.com/kr4uzi/OpenBF2/issues/4)); `Video.con` keeps
  the stored value until a resolution is set again.
- Every successful device reset logs the back-buffer size, mode, refresh rate,
  fullscreen, vsync and multisampling.
- From 1350 lines the console is drawn at a whole-number scale, the back-buffer
  height over 900 rounded (1600 and 1800 lines: 2, 2250: 3), with its bitmap font
  as point-sampled blocks. It shows as many lines, at most the shipped 20, as cover
  the share of the screen retail's console has at 1440x900 (1600 lines: 18 lines).
  Below 1350 lines it is the shipped console.
- macOS: the menu's `.ani` cursors are enlarged by `MenuViewport::bitmapScale`, the
  4:3 menu viewport's height over 600 rounded down (1 below 1200 lines, 2 at 1600
  and 1664, 3 at 1912), so they look no larger against the UI than in the 800x600
  menu. On screen a cursor pixel covers that many back-buffer pixels, kept between
  0.5 and 4 points per cursor pixel (`Platform/macOS/CursorScale.h`): 1.125 points
  for 2560x1600 full screen on a 1440x900-point desktop.
- macOS: Core Animation enlarges the drawable with nearest-neighbour filtering only
  at a whole-number factor (linear otherwise, so 800x600 or 1650x1050 full screen on
  a Retina panel is not jagged).

## Client menu mouse queue

`[CHOSEN, not recovered]`: `SwiffPlayer::update` hands the movie one queued mouse sample
per frame, as recovered, after dropping queued samples that the next one repeats
(`External/gameswf/SwiffPlayer/QueuedMouse.h`). The loading and end-of-round screen
(`BetweenRoundsLogic`) queues the pointer state once per 30 Hz input tick, so below 30
frames a second each frame queues the same state more than once. Without the rule the
queue grows on every frame and the movie falls behind the pointer: at 17 frames a second
a click on JOIN GAME a minute after the level loaded takes most of a minute to reach
the button. The movie still receives every distinct pointer state and button change, in
order and one per frame. A frame that holds one input tick at most, the normal case
above 30 frames a second, queues nothing the rule would drop.
`bf2_swiff_queued_mouse_check` models both rates. A press and its release that arrive
within one frame are still not seen by that screen, as recovered.

## Anti-aliasing change without a restart

`[CHOSEN, not recovered]`, issue #60 (https://github.com/kr4uzi/OpenBF2/issues/60):
retail reports "restart needed" for every anti-aliasing change (`VideoSettings::needsRestart`),
and `VideoSettings::applyToOptions` pushes the level only while the settings repository's
`GSLoadLevel` is empty, so after a match the edit is dropped by the read-back. Here both
follow one rule (`RendMisc/AntialiasingPolicy.h`): while no game is loaded, Apply pushes
the level and no restart is announced; while a game is loaded nothing is pushed and the
restart notice stays. The renderer switches the level the way every start does
(`videoOptionsChangeResolution`: device reset, multisample probes, define rebuild). Two
renderer changes keep nothing stale: the probe's force and disable bytes, which only ever
became set, are cleared before the probe re-derives them, and a switch that changes the
`HASALPHA2MASK` define marks the effects for the reload the next level load runs
(`dirty116`..`dirty118`, as a texture-filtering change does). Other multisample users
(terrain, vegetation, post-production, render targets) read the state at draw time or are
rebuilt by the device reset. `bf2_antialiasing_policy_check` covers the rule; the
renderer side is verified by reading only.

## Client menu disconnect

The stock `mainMenu.swf` disconnect page queues `dice.bf2.Logic.disconnectGame`
through its UpdateManager, then polls `Logic.isGameRunning` while displaying the
disconnect modal. A missing native callback leaves the game running and the page
waiting indefinitely. `SwiffPlayer.cpp` registers the callback in the rebuilt plugin.
It requests shutdown on the player's host while the separately looked-up registry
host owns the busy cursor. The registry host may be absent; the player and its host
are required. Arguments are ignored and the ActionScript result is left untouched.

This bridge follows the original x86 BF2 1.50 `SwiffPlayer.dll` (MD5
`b4ef39939007a555f23829824c021e35`): registration at `0x1004DFC3` binds the
callback at `0x1004CB10`; `0x10013520` establishes the cursor/busy scope. The callback
invokes host slot `+0xB4`. In BF2.exe, `SwiffHost::requestShutdownGame` at `0x491860`
queues event 17, and `BF2Engine::renderMenu` at `0x40BD10` consumes it through
`shutdownGame(false)`. `SwiffHost::isGameRunning` at `0x486C90` reports whether
the global game still exists. The movie clears its modal after that becomes false.
The movie library is client-only; there is no dedicated-server ELF counterpart to
this callback. No host layout, event ID, or network protocol changes are needed.

`Code/Tests/swiff_disconnect_runtime.cmd` resolves the registered ActionScript
member instead of calling `SwiffHost::requestShutdownGame` directly. It takes a
fresh native plugin object directory and an isolated test output directory. The optional
`native` argument remains accepted. Distinct registry and player hosts expose
incorrect cursor ownership; the callback must preserve call order and the
caller's result even when the host returns false. This boundary check does
not establish joined-client teardown or reconnect stability. The existing
`swiff-native-as-host`, `swiff-host-bodies`, and `RW-88` frontiers outside this
callback remain subject to their existing recovery and validation requirements.

## End-of-round and load-game menus

`EndOfRoundLogic` (class ID 121015) and `LoadGameLogic` (121038) implement only
`IMenuLogic`. Their factories follow `BetweenRoundsLogic` and precede
`LocalProfileManager` in the client module list (BF2.exe 1.50 x86
`0x430BDA` / `0x430C19`). They are absent from dedicated builds and from the
client's runtime dedicated class list.

The retail allocations are 0x44 and 0x38 bytes, with primary tables at
`0x8A2AF8` and `0x8A2C08`. Both contain the reference count, enabled/frame flags,
borrowed player/host/renderer/console pointers and the saved control-map name.
EndOfRoundLogic additionally stores a mouse-button byte and two coordinates.
Native pointers and STL members follow the rebuilt host ABI; macOS x86_64 sizes
are 88 and 72 bytes. These native sizes do not validate the retail x86 layout.

EndOfRoundLogic loads `EndOfRound.swf`, disables the mouse device and forwards its
cached pointer state. Its Escape-key input queues menu event 15 while a game exists
and no host request is pending. `BF2Engine::activateMenu` accepts its class ID
(`0x4033B0`, selection `0x403426`, creation call `0x40344C`). LoadGameLogic loads
`loadGame.swf`, activates all input devices, samples unscaled mouse axes multiplied
by 30 with truncation, and forwards console input when the console is open. Its
Escape-key input queues event 9 while a game exists. No direct creation caller for
LoadGameLogic was found in the retail executable; publishing its factory does not
add a new menu transition.

Both logics enable the menu before looking up the movie services, preserve partial
state when a required service is missing, and disable/unload it during teardown.
Their resize and window Escape callbacks are shipped empty bodies. Menu input has
no return value; the engine discards it. The separate `BetweenRoundsLogic` remains
the loading and between-round screen selected by ModuleGame events 3 and 9
(`0x410865`); events 7 and 8 do not create either of these classes.

`Code/Tests/menu_logics_runtime.py <build-directory>` checks the production class
list, factory lookup, native fields, lifecycle and input paths with headless
collaborators. It opens no window and initializes no game, content or audio device.
It also checks that the dedicated executable and dedicated compilations of the two
source files contain neither class. Movie appearance and live menu transitions
require separate client validation.

## Object-owned sounds

Weapon components request `Fire1P`, `Fire1P_Outdoor`, `Fire3P`, and their other
samples through `SimpleObjectTemplate::createSoundFromTemplate`. The client factory
looks up `S_<object-template-name>_<sound-name>` with sound class ID 9986001,
requires an engine template and a nonempty filename, then passes that template and
the owning object to `BfSound::createSound`. That facade assigns the sound's owner
and obstruction evaluator. The same factory serves vehicle, projectile, soldier,
and ambient object sounds.

The original BF2 1.50 x86 BF2.exe client implementation is `0x624A20` (image MD5
`4c843dcee79388341f72c3a7adb1ace6`); weapon initialization at `0x608920` calls it for
all eleven weapon sound slots. Its four `impl()` calls and
two filename reads are preserved, as are the runtime dedicated-mode and missing
sound-facade guards. The symbolized dedicated ELF implementation at `0x081F2760`
returns null without looking anything up. The shared source now selects that
server implementation only for `DEDICATED=1`. Previously, the server body was also
used in the client, leaving every weapon sound slot empty before firing reached
the audio engine. This recovery changes no interface layout or sound-file format.

`Code/Tests/weapon_sound_runtime.cmd <isolated-output-directory> client` checks the
factory guards, owner forwarding, all eleven weapon sound slots, single and
automatic third-person firing, stopping, and sound release. Run it again with a
different output directory and `dedicated` to check the server's null factory.
The fixture copies the selected production bodies verbatim under their real
headers and compiles the actual weapon sound component; its surrounding observers
provide no audio device or game world. `BF2_TEST_FACTORY_SOURCE` can select a
pre-fix source snapshot to verify that the client regression fails before the fix.

Factory and weapon-component checks establish sound creation and playback dispatch;
they do not establish audible output from a live joined client. Device playback,
first/third-person mixing, and repeated gameplay still need runtime validation.
Existing `bfsound-debug-draw` frontiers are outside this factory and remain unchanged.

Soldier templates create their `Death`, `Revive`, `Swim`, `Swim_Still`, and
`Swim_Sprint` sound children through `SoldierTemplate::templateInitialize`
(BF2.exe `0x5F4830`, ELF `0x081B8C20`) and the static
`SoldierSound::initTemplates` helper (BF2.exe `0x7E2AD0`, ELF `0x083F2EC0`).
This runs after the manager assigns the soldier template's name and before its
`.tweak` file activates and configures those children. Without this hook, stock
`ObjectTemplate.active S_<soldier>_Death` selects a missing template and the live
soldier's Death sound lookup returns null. Both images create the children;
dedicated sound creation still returns null. The death dispatch and first-person
damage gate remain those of retail (`Soldier::handleMessage`, BF2.exe `0x5A7570`,
ELF `0x081ACD90`; `SoldierSound::die`, BF2.exe `0x7E2CB0`, ELF `0x083F35E0`).

Live soldier construction also resolves the template's optional name cache after
creating its sound object and before initializing animation (ELF
`0x081A67A3..0x081A67F9`, BF2.exe `0x5AC728..0x5AC745`). A null cache causes an
object-template manager lookup, including when the name is empty. Failed lookups
are retried by subsequent soldiers; a successful result is borrowed. No console
property writes this name in the Linux server image, and no downstream cache reader
was found in the ELF. Its intended feature remains unresolved.

Root vehicle initialization also creates a `GroundContactSound` when the client is
not in dedicated mode and the template's `groundContactVolume` exceeds float epsilon
(BF2.exe `0x5FA887..0x5FA93A`, constructor `0x5F4CB0`). Its fixed sound node borrows
the vehicle; the vehicle owns the carrier and stops/releases its sound before deletion.
Wheel discovery follows allocation. The existing tick and material-change paths
(`0x5FBCDB..0x5FBD67`, `0x5F4DD0`, `0x5F4D20`) drive the retained null sound or
the material-pair sound through the proportional controller. Dedicated images leave
the carrier null.

## Local ambience and vehicle audio inputs

[CHOSEN, not recovered] [Sound design #21](https://github.com/Ryan1490/OpenBF2/issues/21).
The client classifies looping ambient recordings once. Only single-subject
recordings or explicit ambient roles respond. A generic bed, a mixed list,
a timed effect or an unknown subject keeps its authored envelope. For a known
single-subject template use `ObjectTemplate.soundCategory ambience` and
`ObjectTemplate.soundRole insects`, `birds`, `wildlife`, `wind`, or
`vegetation`. Use `bed` to preserve the original level. The three internal
template bits used for explosion bass carry the control only for Ambience.
There is no new virtual method or file format. `sound.setProperty "local-ambience" 0`
disables observation, timing and wind adjustments as well as local gain changes.
Disabling the sound rework does the same.

At audio ticks the OpenAL voice reports nearby audible weapon events and blasts.
A moving aircraft loop above the listener can also disturb wildlife. The engine
retains sixteen neighbourhoods, keyed by distance in three dimensions. A 2D
ambient samples the listener position, a 3D source its own. Independent wildlife
playlists check up to eight alternatives for duplicate file references. Only
unattached wildlife loops outside zones with no parameter drivers, explicit
intro and outro markers and a loop of at least two seconds qualify for a
0–2 tick onset offset and up to 0.6% rate variation. Existing seeds supply
both variations. Markers and object stops remain under the author's control.

At each audio update the client combines the existing shelter and seat signals
with height above terrain or water, facing, and the global weather wind.
The internal `listener-air` value scales map wind and foliage. The seat still
gates the separate travel loop. The loop fades at 0.35 m/s or below even in
strong weather. No additional rays, voices or object scans are needed.

`EngineSound::driveState` is a client snapshot for the current engine update,
after computing the normalized audio RPM. Supply the actual wheel material or a
negative sentinel. Reduced network precision can limit the command to its sign.
The raw gear is retained even if the existing playback later clamps it.
`WheelSound::wheelState` must be sampled before Spring consumes collision data.
No collision observed does not prove a wheel is airborne. Invalid readings
are unavailable, including mechanical load, slip, angular speed and compression.
Neither query runs in the current production mix. No data crosses the network.

Run `Code\Tests\sound_environment.cmd` from a Visual Studio developer prompt
for synthetic role, neighbourhood, return timing and mechanical-state checks.

## Client material effects

Persistent explosion effects append to their list, so player visits and ageing follow
creation order (BF2.exe `0x005C46E0`/`0x005C4740`, ELF `0x0812D820`/`0x0812D890`/`0x0812D900`).
The second PE factory is shared by TearGas and Molotov. The original GCC list stores
a pointer to its heap header: `[list]` is `end()`, while `[[list]]` is `begin()`.
The same distinction preserves creation order in the template manager, authored item
replacement order, rider entry order, missile point history, additional resolver
addresses, the AI plan-variable list and the debugger stack. Their source comments
record the individual instruction checks.
The content-free `persistent_effect_order_runtime.py` check exercises production
factory-template insertion, ageing/removal, item replacement and additional resolver
addresses without starting the engine. Its synthetic resolver reaches the extra-address
branch that normal IPv4 `h_length == 4` skips; it performs no DNS query or socket operation.

`Soldier::triggerFootStepEffect` follows BF2.exe `0x5A7A50..0x5A7C08`: standing
soldiers with an occupant outside first-person view create the material-pair effect
within the camera distance limit (20 units by default). The transform includes the
configured vertical offset and velocity lead; effect bundles receive a collision plane
before transform assignment, initialization and message 0. Dedicated images retain
the empty body. `EffectBundleTemplate::preCache` also warms child mesh-particle
geometries after the base call on its first client precache (`0x642250`).

Aircraft downwash remains missing: `AirDraftEffectBundleTemplate` is reconstructed,
but its client runtime `AirDraftEffectBundle` is absent. The retail factory at
`0x646880` constructs a 0x1D0-byte x86 object through `0x646400`; its runtime
layout, virtual overrides and material/effect/sound ownership must be recovered
together before enabling this factory. The current dedicated null factory does
not establish client downwash support.

## Content and the console

Aircraft downwash is created by the client `AirDraftEffectBundleTemplate` factory;
dedicated factories return null. Its runtime selects material-cell effects and
sound using the aircraft engine and a downward object/terrain query. See the
[air-draft recovery contract](recovery-notes/Game/air-draft-effect-bundle.md)
for the client vtable, lifecycle, stock aircraft references and validation limits.

`.con` files are executable engine configuration. The console binds command names such as
`ObjectTemplate.*`, `Object.*`, and `sv.*` to typed engine operations. Templates describe
shared object definitions; instantiated world objects carry live state. Registration and
load order determine which names and resources a script can use.

Console handlers capture converted arguments before publishing their result flag and
selecting receivers when the original executor does so. Owned strings and copied vectors
must survive callbacks that reuse the console's argument storage. Genuine image differences
follow the client PE in every client build and the dedicated PE on Windows; other dedicated
builds follow the ELF. This includes the second string-copy ordering in template, pickup and
heightmap commands, light normalization and effect-intensity NaN handling. `Object.setIsInTweakModeRecursive`
retains both retail registrations, which are visible in registry enumeration. The ELF contains
the HUD-component console list and its module initializer, but dedicated startup never constructs
`HudCompModule`, so those bindings are never registered. The dedicated PE omits both the list
and module construction. Clients construct the module and register the list.
The construction witnesses are ELF `0x0813B120` and dedicated PE `0x004240B0`;
the PE's 25-module sequence ends with `SpawnSystemModule` before registration at `0x00424AAE`.
Legacy console lookup returns the first active binding of a matching name, skipping inactive
duplicates. If none is active, dispatch takes the unknown-binding exit. Dispatch checks activity
again on the returned binding; that refusal requires activity to change after lookup.
Client settings and local-profile setters also own their string inputs, including both
server-list names and all four demo-bookmark strings. Their console selectors retain the
original settings interfaces for virtual dispatch. `VehicleHudCompTemplate::getVehicleIconPos`
returns an owned `Vec2` in both images; its virtual signature must not borrow the member.

`ObjectTemplate.seatInformation` retains its two independent registrations. The general
Bundle `listTemplates` command also has a separate Wing-gated registration in the vehicle
module. Registry enumeration exposes each entry. Camera-template `cameraSwayDofMin`,
`cameraSwayDofMax`, `cameraSwayRightMin` and `cameraSwayRightMax` accept and return degrees;
their stored fields use radians. The executors multiply by the shipped binary32 conversion
factors on SET and GET without clamping the angles.
`ObjectTemplate.torque` enforces a minimum of `0.1` in the console executor, independently
of the engine's plain field setter, and retains NaN. Bundle `setPosition` and `setRotation`
snapshot their vector and any explicit index before receiver selection. With an omitted
index, the ELF reads the selected member after the receiver query; both PEs read it before
that query. This follows the same image-selection condition, `!DEDICATED || defined(_WIN32)`.

The legacy line executor supports `var v_name`, `var v_name = value`, and
`const c_name = value` (BF2.exe `0x69F382`/`0x69F4F0`, ELF
`0x8445501`/`0x8445F5E`). Keywords and declaration names are case-insensitive.
Declarations belong to the current scope; lookup searches outward. A duplicate
variable declaration overwrites its local value and reports an error; a duplicate
constant reports an error while preserving its value. Names remain literal and
cannot be quoted. Initializers expand whole `v_`/`c_` references, including inside
quotes; there is no embedded interpolation. Quotes preserve spaces and tabs.
An initializer's `=` must be its own token. Names are checked only for the prefix,
so `var v_name=value` instead declares an empty variable named `v_name=value`.

`return` ignores its arguments and suppresses subsequent lines in the current
script scope; it is an error at global scope (BF2.exe `0x69F26B`, ELF `0x84406A3`).
For ordinary bindings and `echo`, `command arguments -> v_name` stores the command's
formatted string result in the nearest variable declaration. Token expansion
precedes capture, so a normal destination must already exist. The raw destination
name is retained, and capture tokens are excluded from command arity. Retail
accepts and discards one additional token after the destination (BF2.exe
`0x69FBB0..0x69FC46`, ELF `0x8444C4D..0x8444CCB`). `echo` concatenates its expanded
arguments without inserting spaces. `run`/`include` also strip and process capture
tokens. Their arity switch preserves an unusual shipped argument placement
(BF2.exe `0x6A0070..0x6A0B86`, ELF `0x844132D..0x8442993`): with zero through four
script arguments, the incoming line result becomes argument five; with five
through seven, it becomes the next argument. The script's `v_result` then goes
to the discarded-output sink, so capture stores the incoming line result.
With all eight arguments supplied, `v_result` reaches the line result and capture.
A refused script call returns error status 2; a successful call returns 0.

`beginNoExecution` counts nesting in the current scope. It suppresses method,
echo, run and include execution after argument/capture validation; declarations
and `return` still take effect (ELF `0x843FB0C`, `0x844003D`, `0x8440F3B`,
`0x8441197`). Condition arguments expand before expression evaluation, so an
unknown variable fails before a branch is opened. `if` is rejected at global scope;
otherwise it opens a reset scope (ELF `0x84469CD`, dedicated PE `0x652219`). Branch
variables are local, and an outer no-execution counter does not suppress the new
scope. Rem and no-execution directives precede false-branch suppression. OldConsole
consumes recorded loop lines (ELF `0x8440391`), but its command handler does not enable
recording; the separate `console::Parser` contains while setup and execution, whose
paths remain pending comparison with the original instructions and runtime verification.
Other partial dispatcher paths, including output-file parsing, still need comparison;
these forms do not establish parity for the entire script language.
Argument-limit, property-access, conditional, block-directive, missing-filename,
unknown-command and quit replies retain the shipped wording. Other diagnostic
wording remains project-authored (`[CHOSEN, not recovered]`); the failure causes
and status values follow the inspected branches.
Console category and access are separate metadata. `Console.getCategory` returns the
category's name for inspection/help grouping (ELF `0x084FEDB0`, getter `0x083BE7C0`);
command permission checks read access instead. Console defaults are global: original
initializers execute their registration blocks by control flow, usually from higher
addresses to lower ones, and their final defaults persist into later TUs. The console
table generator's `--check-console-defaults` follows that execution order and checks
each binding plus the final defaults of every source split. Game/Module bindings live
in `Game/Module.cpp`, separately from the ModuleBF2 bindings in `Game/Main/GameConsole.cpp`,
because those original TUs leave different final defaults.

`Console.getActiveMethods` walks the registry's insertion list, filtering activity
and object/member names without sorting (ELF `0x084FF323..0x084FF36E`). Method
lookup is case-insensitive, while listings retain the authored `QualityLevel` and
`ParticleMaxSize` spellings. `listObjectsOfTemplate` belongs to `Object` and
`Editor`. Game-template module initialization registers `c_True=1`, `c_False=0`
and the Landscape/StaticObjects/Ladders/Projectiles collision constants as
1/2/4/8 after publishing template names (`0x08577D94..0x08577ED5`). `Console.run`
returns one raw Boolean byte as a string (`0x0850D006..0x0850D042`), including a
NUL byte on failure; it does not format a number.

Dedicated demo-camera interpolation and the collision culler use `bf2x87` for the ELF's
register intermediates. The cone test stores its transformed position once per component
and keeps each half-extent subtraction extended until comparison. EffectBundle retains
extended distribution results, distance/normalization intermediates and range products;
relative distributions retain the ELF's sample store before the later sign draw. The client
draws that sign first, as BF2.exe does. The forward dot product preserves the ELF's three
explicit float stores. Dedicated normal sampling shares a float cache across Random instances;
an internal `bf2x87::Real` carrier preserves its first extended return through EffectBundle's
distribution multiply/add without changing Random's public float API. Client arithmetic
keeps the BF2.exe path and its normal 24-bit precision. Numeric checks distinguish these
stores from FSTS spills that leave the extended value live in a register.

Ricochet and penetration rebuild their frames in the arithmetic of the selected
image: ELF extended registers on native dedicated builds, dedicated PE 53-bit
registers under MSVC, and client PE 24-bit operations. `ProjectileFrame.h` keeps
the stored vectors separate from the register values used to calculate their
lengths. The ELF forward length is `z*z + (y*y + x*x)` before narrowing;
normalization scales the stored floats by an unspilled reciprocal square root.
Penetration spills the first product of the up-row x component before subtraction,
then reloads its stored x for the length; ricochet retains both register values.
Their up-row near-one tests narrow the difference to float. Both PE images store
length before testing it and store each deviation addition separately. The
ricochet PE also spills the y/z deviation products. The client exponential
samplers retain the logarithm through multiplication, and projectile lifetime
subtracts double world time only after storing sample plus launch time.

Ricochet and penetration message 29 timing retains the lifetime product through
the launch-time addition before storing the total. Native dedicated follows the
ELF's float world-time spill; both PE paths subtract the double world-time return.
The soft extended square root still uses binary64 libm, so its normalization is
not bit-exact with every x87 FSQRT input.

Dedicated tick conversions distinguish a stored float product followed by
CVTTSS2SI from an unspilled product followed by truncating FISTPLL. The shared
`TickConversion.h` helpers preserve those stores and integer-indefinite results.
The numeric-only `bf2_tick_conversion_check` starts no engine services. The
[dedicated arithmetic audit](tracks/bf2/dedicated-arithmetic.csv) records which
functions were compared instruction by instruction and which received only a
structural comparison; deferred rows are known remaining differences, not
equivalence claims. Its scope is Projectiles, Weapons and the actual singular
Vehicle directory (console bindings); vehicle implementations under Game are
outside that inventory except for the tracked-turn computation below.
An equal verdict concerns the local arithmetic and explicit stores, not all
transitive callees or an unspilled x87 return crossing a native
float API. Native public float returns still materialize at their API width.
Nonvirtual native companions preserve the inspected soldier recoil chain through
the weapon and soldier forwarding methods. Input yaw spills across the pitch query;
the pitch member copy leaves the value live for the angle addition. First-person
animation keeps recoil, time-step and spring products live through displacement
addition. The native dispatch recognizes the shipped component/weapon classes and
keeps other implementations on their declared float API; existing virtual slots
and layouts are unchanged. Projectile lifetime also has an extended companion.
The [extended-return audit](tracks/bf2/extended-returns.csv) records caller addresses,
stores and remaining indirect-caller coverage gaps for lifetime and maximum deviation.

The audit now records ELF, client PE and dedicated PE states separately. Fifteen
previously deferred ELF arithmetic paths have native dedicated transcriptions;
three more now cover projectile setup, thrown launch and weapon recoil updates.
Their retail replay is pending. Complete native transcriptions also cover projectile
update, detonation and its trigger predicate, weapon recoil post-fire, soldier recoil
graph generation and target position deviation. The arithmetic table records the
remaining deferred paths and the libm limitations separately.
The fifteen PE counterparts of the first arithmetic sweep and thrown launch have
now been inspected in both images. Local MSVC dedicated sequences include unsigned reload ratios,
spread stores, origin association and normalization; their Windows build and replay
remain pending. Several PC24 models and PC53 expressions still differ, as the table
records. Both PE debug ballistic arms retain queries without ballistic arithmetic.
Default follow is complete in the native dedicated arm. Its horizontal basis keeps
the first near-one difference extended, spills the second difference to float,
and normalizes stored lanes using live squared lengths and reciprocals. The typed
follow-state invocation drives the complete function; `followHorizontalBasis`
also drives the actual basis helper without object callbacks. PE follow arithmetic
and retail replay remain pending. Detonation's discarded normalized copy has no
observable effect; its original normal registers drive the push-out.
Fire/MultiFire
origins and collision normals reuse `ProjectileFrame.h` only where the live
length, inverse and near-one spill match. Ammo's total reload percentage computes
its ratio before checking auto-reload, adds zero-extended tick words in the
denominator, then reloads the deadline and clock for an unsigned expiry test.
Soldier deviation preserves the live accumulator comparisons and final sum.
Its nonvirtual `getMaxDeviationExtended` companion exposes the ELF register return
for native dedicated consumers and replay. The original float API narrows explicitly;
this does not complete the indirect-caller audit. The arithmetic table also records
all 27 single-operation functions previously omitted from the sweep, including
signedness, integer conversion stores and live comparisons. Return boundaries that
still narrow are identified separately from equal stored outputs.

The team-kill window subtracts the float launch time from the exact double clock:
extended in the ELF, PC53 in the dedicated PE and PC24 in the client PE. Client
projectile timing and the played-time update share `Platform/FloatPrecision.h`.
It rounds a double sum to odd before conversion to float, avoiding a second
ties-to-even rounding at a binary32 midpoint. The numeric-only
`bf2_client_float_check` compares this with PC24 x87 instructions on Intel hosts.
Subtraction has its own error-free difference path so a NaN subtrahend retains
its sign. With two NaNs, the carrier may retain the first payload while x87 selects
the larger significand; NaN-bit parity remains unverified. Client network read/write counters also use this PC24 carrier for the
exact integer load plus stored float; native dedicated keeps the ELF's integer
conversion to float before addition, and Windows dedicated keeps PC53.
Projectile setup snapshots position before querying water level, rather than
terrain height. ELF normalization keeps the scaled lanes live through the
underwater-speed products; both PE normalizers store those lanes first.
The inspected water return is float-exact: the cluster forwards the heightmap's
local query, which returns either its float sea-level field or a float grid cell.
`checkHeight` keeps terrain on unordered selection in all three images. The ELF
instruction-byte oracle confirms the stack order; it contradicts the earlier
review's proposed water-on-unordered selection. Both dedicated arms add two
without a float spill; the Windows dedicated arm uses PC53. The extended-return
audit also excludes `PlayerControlObject::regulateInput`'s candidate: its receiver
is the root object's physics node and the slot is `getGravityModifier`.

The dedicated native maths-library value policy is `[CHOSEN, not recovered]`.
`Platform/X87Transcendental` evaluates instruction functions with fixed integers,
using Q112 enclosures followed by Q240 when the first enclosure cannot certify
nearest/even binary80 rounding. Trigonometric reduction uses the instruction's
66-bit pi (`0x3.243f6a8885a308d3p+0`); FPATAN uses mathematical pi. There is no
host libm, host long-double computation, mutable cache or slow test-oracle link
in this library. Counters belong to the caller. The second step uses longer
polynomials, independently generated Q240 tables and six reciprocal iterations;
exact subnormal atan midpoints use the one-sided identity atan(r)<r. A residual
rounding ambiguity deterministically rounds the Q240 center, with an explicit
`uncertified` counter. Tests reject every such residual. An unsupported fixed
kernel domain emits a `bf2x87::transcendental::evaluate` diagnostic with the operation,
both binary80 argument bit patterns and the occurrence number, for the first eight
occurrences and then every power of two, so a failing argument in a per-tick path cannot
flood the log; it increments the same counter. Raw F2XM1 outside its finite domain selects the nearest
supported endpoint's result (-0.5 or 1); a bound failure without a computed centre,
or an unknown operation, returns a quiet invalid result. These diagnosed fallback
values are intentional server-continuation policy, not certified arithmetic.

`X87Compat.h` provides extended, float-stored and double-stored library helpers.
Their scalar compositions assume the period glibc i386 value paths described in
[the reference documentation](../Code/Tests/x87_reference/README.md); the deployed
retail `libm.so.6` has not been identified. The double acos path factors
(1-x)*(1+x); float acos/asin use 1-x*x. Expf uses the separately rounded FLDL2E
product, FRNDINT, subtraction, F2XM1, addition and FSCALE. Scalar trig continues
C2 inputs with FPREM1 against doubled FLDPI before the instruction's own reduction.
The powf composition returns 1 for both +1 and -1 raised to either signed infinity;
the period library may instead have returned NaN for these four inputs.
The logf and nonintegral powf paths choose FYL2XP1 when |x-1| is at most the
binary64 constant 0.29, otherwise FYL2X. The helpers also assume that the period
C wrappers (`acosf`, `logf` and the others) return the composition's extended ST0
result without an extra rounding. All three are assumptions about the period
library; none has been verified against the deployed retail libm.
Raw instruction helpers and Windows/client policies remain separate. Exception
flags, errno, alternate control words and wrappers around period libm are outside
this value policy.

The policy settles the parked native `sinf`, `asinf` and `powf` host-dependence
questions: recoil/target-position sine, follow's asin-to-degrees conversion and
soldier graph powers use the fixed library carrier. At a live instruction site,
the intent is a fixed value within the spread retail servers had; correctly rounded
instruction results can match neither measured processor's approximation. This
does not establish a spread bound for a composition. A live library result must
remain extended through its consuming operations to the image's first store;
stored sites explicitly round at their destination width. Call replacement alone does not
establish its intermediate arithmetic, spill positions or whole-function parity;
its arithmetic row remains open.

The following sites use the chosen value policy and must not be described as
equal to the original library. Addresses identify calls in the ia-32 images.

| Result path | bf2 calls | libaidll.so calls |
| --- | --- | --- |
| Live powf (10) | `081C24A2`, `0827D769`, `0827D94D`, `0829F549`, `083AE520`, `083AE5CB` | `001C976E`, `001C982A`, `0020BADC`, `00329C9B` |
| Live expf (2) | `081E3F0F` | `002CEC71` |
| Live acosf (58) | `08169239`, `0816D938`, `081A7ECD`, `081CB434`, `0828D0AF`, `0828D3C1`, `082A2142`, `08350046`, `083FB6E6`, `083FB79C`, `0840C1C9`, `08430FA1`, `08600E70` | `001BD300`, `001BD3F0`, `001EC07F`, `001EC84E`, `002B2D97`, `002B2F57`, `002B5D7E`, `002B5DFC`, `002B8F13`, `002B8F7C`, `002BA929`, `002BB857`, `002BD7AC`, `002BE5AD`, `002C05D1`, `002C064F`, `002C1A0B`, `002C1A8A`, `002C1ACE`, `002C1B3C`, `002C1FE9`, `002C20AB`, `002C2385`, `002C25CA`, `002C4B31`, `002C4E47`, `002C62CD`, `002C8228`, `002CCFFF`, `002CD06E`, `002CFCA7`, `002CFD10`, `002CFEA6`, `002CFF55`, `002D02EC`, `002F675A`, `002F78E9`, `002F7945`, `002F79A7`, `002FE197`, `0036C4F3`, `0036C5D6`, `00396333`, `003965C3`, `003E56A8` |
| Double result stored as double (6, including a conditional sine spill and a live return its sole caller stores at `0835B259`) | cos `080C79A0`, `0835A2E4`; acos `08359A7A`, `08359CBA`, `0835A9EB`; sin `0835A2F2` | — |
| powf, and expf inside the complex power, stored as float before arithmetic (9 inventory rows) | powf `08127965`, `083AE4E4`, `083AE5E0`, `083AF5F7`; expf `083AF57A` | powf `001C971A`, `001C983B`, `001CABE6`; expf `001CAB5C` |

Float-stored powf and expf agreement rests on the recorded corpus, not a full-domain proof.

No live library result is known to be narrowed before the image's first store
in the inspected result paths. This is separate from the library argument and
the operands that consume its result. The two result frontiers that were (libaidll.so
`001C837E`, bf2 `0816D4A3`/`0816D505`) continued with the register after a non-popping
store; `Aimer::getFiringDirection` with `getImpactTime` and `calcParabellicXDistance`
with its consuming compare in `calcArtilleryAngles` now carry those values as the image
does, each compared as a whole function. The result-path audit followed the 41 live
rows that continue after a non-popping store or return up to the death of the result.
Those result-only checks do not establish the argument path or a full function.
The library-argument work list records 80 library-dependent live sites with result
paths compared through their final consumer, four with hand-checked result consumers
and checked arguments, and 141
at the call boundary only. The 225 library-dependent live rows include two with no
dedicated factory caller. Argument computations have recorded comparisons at 84
sites; 141 remain unchecked, including those two factory exclusions. Checking a call
boundary does not establish its argument expression. Result-path coverage alone
does not establish a whole function; the remaining-function inventory records
whole-function verdicts and their validation limits. Including library-independent
roots and remainders, the work list has 973 live rows: 310 result paths have full
comparisons, four have a hand-checked continuation, and 659 have only a call-boundary
check. Argument paths are checked at 314 rows. Engine/shared sources account for
616 rows, with 305 argument paths checked and 311 unchecked. Under the current
frequency evidence, 17 unchecked engine/shared rows in eight functions are rated per
tick or per event; those ratings include possible slot paths. Including unresolved
dispatch candidates raises this to 192 rows in 97 functions. This includes
shared mathematical code in the AI image. These open rows require comparison before
the per-tick/per-event coverage can be called complete. The comparisons include the earlier 32
sites in the antenna, rope, UAV, camera, ragdoll, artillery, commander drop, collision,
skeleton, bot firing, mine-placement and tank-direction functions, and 17 sites in
`Random::getNormal`, `Trigger::handleTrigger`, both image copies of `getRotationZXY`,
`Quat::slerp` and `EngineSound::updateSwayEffect`.
The [argument/result evidence](tracks/bf2/library-argument-paths.csv) records 124
paths in 73 functions, with their argument stores and complete result
continuations. The evidence includes explicit register-stack traces across root
fallbacks. The [reversed x87 operations](tracks/bf2/library-reversed-x87.csv)
record 84 `DE E0..FF` opcode pairs; additional traces
record their relevant opcode bytes beside the argument/result evidence. Bytes establish subtraction
and division direction independently of the listing mnemonic. Area projection
retains live endpoint differences, length and distance before its float winner
store. Armor hit direction retains the Y/X/Z squared norm and reciprocal, with
only the signed near-one difference stored before the epsilon comparison.
The production fixture checks both functions against independent instruction-width
oracles and rejects restoring either original source body. These paths do not
establish client sessions, deployed period-libm identity or whole-function equality
for the other functions.
Object relevance retains live position differences and the distance root through
cone scoring, stores falloff at the observed boundary, and spills priority before
the conditional object query. Grid sizing squares live extent differences, halves
the live diagonal root before its float store, and reloads float extents for the
centre and culler arguments. Repair spheres compare their float radius with the
live distance root, rejecting unordered values. The content-free
`bf2_object_priority_fixture_check` calls all three production functions with
independent instruction-width references; reinstating each function's float
intermediates fails its corresponding nearest-mode block. These are arithmetic
and callback-argument checks,
not replication traffic, map loading or vehicle-repair gameplay acceptance.
The matrix and quaternion checks
include alias reloads and directed rounding. Ladder-exit, window-effect and IK
matrix copies explicitly quiet signaling NaNs only in the lanes loaded through
FLDS/FSTPS; the other lanes retain their raw words. This avoids relying on a
compiler to preserve a float-to-extended-to-float conversion. Their numeric
failures print the original lane operation and actual/expected bits.
The ladder camera snapshots its transform, tests the live top-minus-offset band
with an ordered comparison, repeats the top query, and stores only the final
cosine argument. Its independent production fixture is built; execution remains
unverified. POV conversion retains its divide-by-100 and radians scale until the
sine/cosine argument store. The production input fixture rejects restoring the
intermediate float quotient. The projectile normalizer preserves the speed-root
spill on its unordered fallback; its artificial retained-operand test covers the
helper contract, not a distinct reachable finite projectile state.
The production non-MSVC PE UAV arm uses the tree's deterministic arc-sine policy
and the PE multiply sequence on every native client platform. The precision rows
call that production arm, without establishing MSVCR71 CRT identity. MSVC checks
the three recorded PE stores for +1, -1 and 0.70710677 through its production CRT
arm, at PC24 and PC53 on x86. Other MSVC table inputs remain unverified.
Sound sway retains the live gear division,
downshift amplitude and remainder/frequency products before its sine argument store;
the caller's noise gain and speed/countdown calculations retain their observed widths.
The two FX logarithm rows have no original dedicated instances: the template factory
returns null and both EffectBundle constructor entries have no incoming references.
Their renderer-getter return width remains unverified; the factory exclusion does not
establish numeric equality for those unused paths.
The artillery launch argument,
direction normalization, horizontal scale and length, and yaw numerator now retain
the listing's live values and scratch stores; collision-type arguments, spawn-facing
normalization and camera speed/phase computations have separate numeric checks.
These checks exercise arithmetic helpers, not artillery firing, camera gameplay or
an audio device. Production RNG/cache and full multi-block replays have separate
validation limits from these arithmetic checks.
The dedicated quaternion codecs retain their live normalization lengths, exact unsigned
quantization mask and truncating 64-bit integer conversion; decoding spills the quotient
before remapping it. The three-component reader keeps its squared sum live, clamps
unordered sums to one, and preserves positive zero for a missing component with a
negative sign bit. Normal-vector decoding retains the azimuth remap and both
quanta live; elevation reloads its float remap before multiplication by pi.
The three compressed-vector writers retain live differences through
their selector norm and use the separately stored float differences for payloads.
`bf2_bitstream_arithmetic_check` compares real codec packets and decoded components
against independent listing-width expectations, including exceptional values and
truncated raw input. Its 2,613 assertions pass and distinguish the two angle-remap
paths. Replacing each
of the five corrected production codec functions independently with its previous body
makes that check fail. It does not exercise a network session.
The production engine-sway clock path consumes the extended wall-clock quotient
directly at its float store. A memory-only production fixture supplies deterministic
POSIX ticks and checks both sides of a float midpoint; it fails with the binary64
return path. The related state fixture mutates frequency settings at the OS-clock
boundary and checks the subsequent production reload; its content-free sound
block passes all 12 assertions.
Supply range tests and damage-direction normalization also retain their observed live
intermediates. Supply damage follows the original position-callback order and retains
the game-logic receiver read at entry. Their real-body observer fixture is built but
has not executed under the required offline profile.
Both ELF copies of perspective-frustum setup retain the live half-FOV through
the aspect division, the live side-plane norms and the live near/far sum through
halving despite its scratch float copy. Their numeric checks exercise the public
body's parameters, planes, matrix copies, centre and alias cases; derived corners
and bounding-radius arithmetic remain unverified. Collision-effect frames retain
live dot and cross products, the two normalization paths' distinct comparison
stores, and raw up in the final cross product. Independent numeric checks cover
these stores; the real static-method fixture still requires offline execution.
Effect-property evaluation compares the live acceleration root before storing its
maximum, follows the original affector order and keeps the range/product chain
live through dispatch. Its sound clamp preserves unordered values. The native
dedicated `EffectPropertyScalar` return carries `EffectProperties::updateVar`'s live
quotient or descending complement; the six EffectBundle call sites and two
WheelEffectBundle call sites narrow with named stores at their original boundaries.
The client-only AirDraftEffectBundle retains its float interface. This native ABI
carrier changes neither the virtual slot order nor serialized object data; native
callers and the implementation must be rebuilt together. Independent checks execute
the real ramp method on both numeric backends; effect callback replay is pending.
Animation sampling retains live phase comparisons, the negative-fraction correction
through frame scaling, and translation differences/products through their final
stores. Its decoder retains the live translation reciprocal and product; the native
`AnimationSampleScalar` return reaches named stores in all four quaternion and three
translation component assignments. The rotation scale remains the image's fixed
float constant. `bf2_animation_sampling_check` exercises both real samplers over
owned channels, including refusal, cache and jitter-call order; it does not load
animation files or establish equality between macOS and glibc random sequences.
The segment-distance solver and its swept-sphere wrapper also match an independent
interpreter of the pinned ELF's numeric operations, including coefficient stores,
all nine region branches, unordered choices and the caller's non-popping distance
copy. The guard re-derives that test program and its constants from the original
image; it never executes the original image.
The capsule-edge solver and its public wrapper match the same form of independent
instruction interpreter. Their checks cover parallel, cylinder and cap branches,
coefficient stores, unordered continuation and point/time publication. The server's
`Vec3::makeOrthonormalBasis` also matches an independent instruction program with
aliased outputs; this comparison does not claim the AI image's different normalization
stores. Rope-link and zipline direction checks retain the distinct live or stored
near-unit differences. Their real object fixtures still require offline execution.
Camera proximity shake retains live differences, distance and strength through its
winner comparison. Zipline terrain queries copy their height before the position
callback. Moving targets retain live activation differences, timestep products and
remaining-distance roots; their unordered translation test continues with the step.
Rotation compares its live positive-wrap candidate and reloads the float result for
the negative-wrap test. Its inlined matrix copy retains the observed quieting stores.
Both numeric backends exercise these arithmetic paths; real Camera and moving-target
state/callback replay remains pending under the offline profile.
The UAV initializer reloads its managed vehicle and terrain service after the
callbacks that can replace them. Control settings have their original early float
copies. Sample roots, radius expansion and height selection have independent numeric
checks; receiver-replacement replay is pending. Its turn-rate table follows the
ELF's live `asinf` return through the multiply at `081CD536`, division at
`081CD54B` and single float store at `081CD551`. The values use the fixed library
policy's independent integer oracle, rather than host libm. The dedicated native
and software degree-constant checks exercise that production arm; constructor
checks remain in the native and float variants.
Collision attribution projects both
velocities using live denominators, tests a float magnitude copy only for the first
projection and compares their live lengths in the original order. The second root's
fallback retains the observed float spill of the first root. Numeric predicates pass
on both backends; real attribution/callback replay is pending.
Replenishment and resurrection collision handlers retain live normalization and the
logic receiver read before their player and armor callbacks. Their distinct return
rules remain intact: refused replenishment returns ricochet's result, while
resurrection discards that result. Numeric direction/contact checks pass; healing,
ammo and resurrection-refusal replay is pending. Ladder exits use the signed
squared-minus-one float comparison copy before taking its absolute value; reversing
that subtraction changes the directed-rounding boundary. Real exit and callback
replay, including that boundary, remains pending.
The land/water collision handler keeps both unit-difference comparisons live,
stores the speed root before its unordered fallback, and selects saved incidence
when the armor angle is unordered. Its speed and damage products retain the
observed widths; numeric checks pass while receiver replay remains pending.
Commander drop deviation retains all four trigonometric calls and their double
spills, followed by a live final Z sum. Actual-method checks cover directed
rounding, 32-bit wrapping distance bounds and the count/order of random draws;
they do not establish equality with the original CRT's random sequence.
Object/object collision retains live excess-speed comparison and clamps unordered
excess to zero. Object/soldier collision compares the first stored squared speed
against the second live squared speed and continues when its stored impact limit
is unordered. Their damage products store only at the observed boundaries.
The shared mass modifier compares its live ratio through both clamps, selecting
the lower bound for an unordered ratio. Numeric checks cover these paths on both
backends; typed damage/callback and mass fixtures await offline execution.
Rope pulling stores signed near-unit differences before taking their absolute
values and quiets previous-position copies at the observed stores. Attachment
sampling reloads the start-particle pointer after callbacks. Its native yaw return
stays extended until the entry caller's float store; this changes a private native
return carrier, so rebuild its callers together. MSVC retains the float declaration.
Entry scoring keeps the argument normalization, live yaw correction and winner
comparison widths, while its position-Y and facing snapshots preserve early float
stores. Numeric checks pass; real rope sampling/particle/search fixtures await
offline execution, and a complete Soldier attachment is unverified.
Detached bundle parts retain one physics-node receiver across the discarded
mobility query and both speed setters, even if a callback replaces the member.
The launch vector keeps live differences through normalization and preserves its
float copies and signed unit test. Independent numeric checks pass; real retained-node
replay awaits offline execution.
Ladder clearance rays add the live `(.2 + up)` sum to the live base before
subtracting their stored start. The second ray adds zero X/Z components; the
top-exit matrix quiets the first lane of each row. Debug probes retain their
discarded arithmetic and reload the transform after the collision query.
Mounting snapshots ladder forward before the soldier-transform callback and
keeps its quiet facing and pitch comparisons. Independent ladder checks pass on
both backends; real ray/LOD/debug/snap/refusal fixtures await offline execution.
Occupied stand-pose exits and successful Soldier mounting remain unverified.
Collision-mesh edge building reads packed vertex indices as unsigned 16-bit
values and uses the original `.866f` threshold. Both edge directions and their
cross product retain the listing's live norms; independent actual-method checks
cover the threshold neighborhoods, high indices and repeated append ordering.
The death camera keeps its wanted-direction bias, clamp products, attachment
interpolation and blended radius live to their original stores. Its terrain
comparison selects the ground on unordered, as the original `FCMOVBE` does.
Independent scalar checks pass on both backends; a pinned instruction program
also checks the actual look-at matrix callee with output aliases and directed
rounding. Real terrain and first-frame replay awaits offline execution.
Broken-window effects keep edge differences live into the normal and retain
each lane's matrix association. Their matrix copies quiet only the three lanes
that the original loads through x87. Effect-size selection retains its ordered
tests and saved-X quieting. Independent normal, centre, copy, selection and
actual bounding-box derived-data checks pass; factory replay awaits offline
execution. Rope link collision reloads the current link and particles after
collision and class callbacks, and after hook notification before midpoint and
rest bookkeeping. Independent sampling and normalization checks pass on both
backends; real replacement-query replay, hook notification and its script and
sound branches remain unverified.
Spawner displacement retains live first-distance differences, stores its first
root before the unordered test, and preserves the enlarged-radius store before
the second live root and budget subtraction. Step quotients and products stay
live through their position stores. The native path also restores callback
ordering, position snapshots, fresh grid-manager lookup and the shipped
unchecked soldier-PCO dereference. The 7,140 numeric checks pass on native x87
and the software carrier with its binary80 square root. Content-free empty-grid
replay covers the query and callback order;
nonempty initialized-Soldier displacement and occupant exits remain unverified.
Zipline animation retains early quiet endpoint snapshots across position
callbacks, the live discarded first length, and both sets of scratch float
stores around acceleration and timestep multiplication. The stores can raise
overflow while their retained extended values still produce zero motion for a
zero timestep. Damage reloads the weak occupant after the server query; matrix
copies quiet lanes 7/11 and consume fresh motion after the transform callback.
The 1,924 checks pass on native x87 and the software carrier, including live roots
and float-store overflow flags. Content-free callback, LOD and stationary replay
covers observable matrix-copy quieting; active
animation callbacks, damage receiver replacement and mounted detach are unverified.
Skeleton IK retains the segment's live extended length through both projected
targets, except for the original float spills on exceptional normalization paths.
Its two unit tests have distinct widths; matrix copies quiet only lanes 4/8/12,
and joint translations retain their original associations. The 31,544 independent
checks pass on native x87 and the software carrier; 672 checks exercise the actual
memory-only method. Full solver pose goldens,
content loading and gameplay remain unverified.
The zipline endpoint query reloads the terrain receiver after the fallback ray,
keeps the origin reference across callbacks and uses the original quiet water
comparison. Its 4,320 arithmetic checks pass on both backends. The container's
object query restores discarded float copies, ordered team callbacks and the
cached line receiver. Its 3,676 checks pass on native x87 and the software carrier.
Content-free callback and refusal fixtures cover both functions; successful
initialized-Soldier placement/detach is unverified.
The container update keeps the shipped identical endpoints in its refresh
projection, preserves discarded float copies around acceleration and timestep
products, and measures speed from live integrated components after their member
stores. Its 15,848 checks pass on native x87 and the software carrier, including
scratch-overflow flags. The two-pass position search reconstructs candidates at the original call
boundaries and preserves live ladder distances and the final vertical lift;
2,880 checks pass on each backend. The shared soldier-motion suite passes 858,560
checks. Actual search, 54-ray wire-box and no-occupant update fixtures await offline
execution. Occupied refresh, populated ladder-grid replay and gameplay are unverified.
Projectile collision keeps its impact speed live, stores the incidence after
each accumulation, recomputes detonation speed after the tick callback, and
uses the original unsigned ten-tick subtraction. Angle and damage products
retain their observed widths; game logic is loaded after the armor target
query. Its 12,936 arithmetic checks pass on each backend. Rope dismount uses
the general grid query at the attested ObjectManager slot, reconstructs
candidates at each call boundary and reloads the end-particle origin after the
first link ray while retaining the earlier direction. Its 19,252 arithmetic
checks pass on each backend. Actual callback, tick, populated-grid and wire-box
fixtures await offline execution; player retraction, real projectile components
and mounted-Soldier gameplay remain unverified.
Known argument differences remain in AI source: PlaneControl's roll and log arguments,
EntryPlaneMoveToDirection, MouseControl, SensingAgent and the extended instead of
binary64 sums at libaidll.so `00342A99` and bf2 `08413E9D`. This list concerns library
arguments; it does not establish the absence of differences in other arithmetic,
including AI impact prediction.

Callers of extended interface returns (`CoordinateScalar`, `UpdateTimeScalar`,
`TerrainContactHeight`) are also subject to the narrowing guard. The previous warning
inventory counted 83 implicit narrowings; that inventory did not include explicit casts.
The source locations and their image stores require individual inspection. In particular,
`ArmorGLComp::isCloseToGround` already compares the live height at `0821CDDB`; the
float local in `updateStatus` instead corresponds to the actual `08219851` store;
its following comparison retains the live `y - radius` difference at `08219867`.
`isObjectCloseToGround` now compares the live return at `0831CB0C` and retains its ray
offset through the destination store. All 20 engine/shared sites in the original
83-site interface inventory have now been inspected. Spawner fallback placement,
terrain response and overhead-camera sampling retain their observed live values;
the remaining sampled returns use named stores at the image's width. Overhead
sampling follows centre, +Z, -Z, +X, -X, and divides the fifth live sum before its
store. A separate real-body fixture covers these consumers and the camera clearance
paths, including consistent parent/root state and parallel-view early returns.
These content-free checks exercise no server startup or gameplay. The other 63 interface locations are
in AI sources; BFTerrain's two tail returns and WPCloseTo's two caller narrowings
remain part of that work. Inspecting a narrowing boundary does not establish a
whole-function comparison.

The thirteen object, terrain, soldier and codec replay fixtures expose `--list`
and `--block N`. Each listed block is content-free and can run directly in its own
process; none starts the engine, binds a socket or plays audio. The default parent
uses the shared `retail_seams/fixture_blocks.h` runner to capture both output streams
and report a failed child's exit code or signal, including an explicit empty-output
message. Network codec fixtures also retain their separate `--truncated` refusal
probe. Direct-block acceptance does not establish offline server or gameplay reach.

In the native dedicated arm an extended library result has the type `LibraryReal`: it
converts implicitly to `Real` only, and the `bf2x87` arithmetic helpers and operators keep
the type, so a float or double local, assignment, member store, argument or return of a
library result, or of an expression built with its add/sub/mul/div/abs and negation,
does not compile; only `store()` and `storeDouble()` narrow it. Functions that take
`Real` (`wide`, `rootFloat`, clamp/select helpers, and a ternary with a `Real` operand)
can return plain `Real`. The compiler allows plain `Real` to be narrowed implicitly
or explicitly. In an x87 build, the join's `--narrowing` mode inspects Clang's typed AST in both
dedicated image contexts and rejects both forms outside the named `store` and
`storeDouble` definitions, including static, C-style and functional casts, macros,
project templates and conversions instantiated in standard-library or bundled
third-party templates.
System-header conversions retain their definition location and the project instantiation
line reported by Clang; without that diagnostic chain they still fail at the instantiating
translation unit. Unused overload definitions in those headers are excluded by their
AST function-use state. Project function bodies are checked even when unused.
A software-extended build is refused instead of reporting an empty
`FloatingCast` scan; its conversion operators require a separate audit. There is no
site allowlist. Compiler conversion diagnostics also cross-check implicit compound
assignments. Cached AST results require identical compiler flags, compiler version
and fully preprocessed input, including transitive headers, and are invalidated by
AST parser changes. Multiline diagnostic locations within one AST conversion range
count as one narrowing. The baseline has 258 explicit narrowing locations across
65 files and 83 implicit interface narrowings; these counts are locations, not
individual cast tokens on a shared line. The engine/shared migration covers 75
explicit locations and all 20 interface locations, including the previously named
stores. One explicit location is in Camera's runtime client branch, which the
dedicated ELF omits; its existing float boundary is retained, without a dedicated
store-address claim. AI sources still have 183 explicit and 63 implicit locations
to inspect and migrate. These remain guard failures, without a site allowlist.

What the [source-site join](../tools/tracks/library_source_sites.py) checks, through
[a source map](tracks/bf2/library-source-sites.csv) from helper ordinals to
[original library calls](tracks/bf2/library-returns.csv):
- a live row whose source site uses a stored-width helper, or wraps the call alone in a
  store or a float/double declaration, fails; `wide()` identity wrappers and a local
  carrier discarded after its store do not hide that store. A stored row whose site
  uses the extended helper without such a store fails. These are syntax checks, not
  general dataflow analysis: later operations, spills and whole-function parity belong
  to each function's row;
- a live row stored at once passes only when its map entry names the image's first
  instruction on the result as a popping store (`stored-first: <address> <store>`). The
  committed [first-consumer table](tracks/bf2/library-first-consumers.csv) must identify
  that store as the first read of the returned x87 value, in the call's own function.
  FXCH and register copies count as reads, so a store following either cannot qualify;
  this deliberately fails closed.
  A preceding multiply, invented address or alternate `after` anchor fails without
  the images. `--image` rederives the table from local objdump and compares it. The
  source store must have the named width; wrapping a stored helper of the wrong
  width cannot hide its extra rounding. The table contains addresses and operation
  classes, not disassembly text;
- every helper in an active arm needs a map entry and every library call of the
  inventory an active source site; stale entries fail; entries without an address must
  name an unreached definition and are listed;
- every mapped active site requires exact `ELF call` addresses on its source line or
  immediately above it, including every inlined image copy. Ranges and nearby addresses
  do not identify calls. The saved image facts tie each call's library operation to its
  containing function. A missing citation or a citation naming another entry fails.
  The enclosing named source definition is also checked against the original symbol;
  named inlined helpers have an explicit relation to their original containing functions.
  Moving a map row and its source citation together across different named functions
  fails independently of those citations. Overloads sharing a name and multiple image
  copies of one inlined helper still require instruction comparison. Within one image function, ordinal order must follow
  call address order unless both sites are tied or the entry's note records the image's
  block placement (`order:`). Engine/shared sources have 139 annotated helper expressions;
  133 AI source expressions still lack the required exact citations, with nine
  resulting ordinal-order failures and 24 unresolved source-function relations,
  so the complete source join reports 166 AI findings;
- `--binary` rejects prohibited host maths imports in the two built dedicated images. It
  normalizes C math and complex base names, float/long-double suffixes, `_finite`,
  `_stret` and paired sine/cosine entry points, including erf and gamma. Only the
  explicitly listed exact or correctly rounded operations are permitted, with reasons
  beside each allowed import. Host calls folded to constants by the compiler leave no
  import and are rejected by the preprocessed dedicated-source check. Embedded Python
  remains outside this image pair;
- the source scan gives early warnings; the preprocessed dedicated scan fails on host
  calls, including constant arguments. Macro aliases, function pointers,
  namespace aliases, paired sine/cosine and raw `bf2x87` host wrappers are included.
  Source scanning includes `Platform/`; only individually named instruction stand-ins
  and the PE-only UAV policy may contain host calls, with reasons in the tool.
  References outside the individually named PE/presentation policy definitions are rejected.
  PortableX87's sine, cosine and heading definitions are listed as those legacy policies;
  this does not permit host imports in a dedicated binary. Zero-argument exponent accessors
  and the qualified object/tag/format trace sinks are not math-library calls.
  Bare names such as `y0`, `y1` and `gamma` require Clang declaration evidence
  before the preprocessed scan can classify them as scalar variables; function
  references and function-pointer variables remain prohibited. Geom, GeomMisc, RendDX9, RendMisc and
  Sound/SoundEngine contain 166 dedicated compile commands, not client-only files.
  Their text-view exemptions rely on the actual preprocessed translation units and
  binary imports. The complete compilation database has 1,265 dedicated image contexts.

The tools test suite exercises the image-independent join, saved facts, compiler modes
and import scanner with seeded wrong sites and freshly compiled small objects.
`tools/tracks/library_guard.py --build <build> --originals <ia-32-directory>` runs
the suite and every join mode against both built and original images, returning nonzero
on any failure. With `--engine-shared`, it still prints every finding and returns
2 when only AI source findings remain (246 narrowing findings and 166 source-map
findings in the current tree). Exit 1 means an engine/shared or unattributed failure;
exit 0 means the complete check is clean. Binary imports, compiler failures and
image-fact failures remain failures of the scoped check. Existing casts still
requiring migration are guard failures, not exemptions.
The source-level checks cannot see an argument computed at a different width than the
image's, or a consuming operand that differs: those are part of each function's row.

The embedded Python interpreter's `math` module (`libdice_py`) calls the host library
(`acos`, `asin`, `atan`, `atan2`, `cos`, `cosh`, `exp`, `hypot`, `log`, sine/cosine
pairs) and is outside this policy and the `--binary` check. The original server did the
same: its Python called the libm of the machine it ran on. Whether game scripts' use of
these functions reaches gameplay values is open.

The native engine/AI slope getters and field-of-view modifier use a common
extended return representation independent of client/server precision selection.
This is an intentional native ABI choice under the macOS port policy; rebuild both
images together. MSVC keeps the float API. `MapProperties::getMaxSlope`
(libaidll.so `002FE197`) forwards through `MapContainer` without narrowing;
the export calls at `003A8AE4` and `003A8B2A` store double for stream insertion,
while console call `00476C78` stores float at `00476C81`. `BFTerrain::getSlope`
(bf2 `0840C1C9`) also returns the carrier through its shared interface.
The field-of-view modifier's live sine quotient reaches `PlayerLODStats::update`
(`0039B2CA..0039B2D0`) before its distance product stores float. The nonvirtual
engine-sound sway return reaches the target addition and difference store
(`083F207A..083F209E`). CustomCurve's native float callback return materializes
the first float store of every inspected caller, with no intervening consumer
(`0036E05E`, `0036E07A`, `0036E08A`, `0036D9AD`). Other mapped float-return
APIs still require caller coverage before claiming transitive parity.

The measured instruction corpus agrees between both processors and the fixed
policy at binary32. Live primitive values can differ by one binary80 unit.
This is not a universal bound for compositions or stores: the saved powf corpus
contains differences of up to 22 binary80 units after its logarithm/exponential
composition, and some saved cases differ at binary64. Consequently the evidence
does not establish that every double store equals both processors, or that every
composed live return is within one unit. Those claims require a different bound
or further evidence; the fixed policy itself is deterministic across platforms.
The engine/oracle, portable-integer, forced-Q240, recorded-wrapper and numeric-site
checks are described in [the evaluator guide](../Code/Tests/x87_reference/fast.md).
The six previously library-blocked rope, UAV, ragdoll and antenna closure records
are in [the remaining-function inventory](tracks/bf2/server-arithmetic-remaining.csv);
their numeric checks pass, while object replay remains pending offline execution.

An optimized x86-64 corpus batch measured median calls of 0.40/0.41/0.52 microseconds
for raw sine/cosine/tangent, 0.82/0.83 for acosf/asinf, 0.54 for atan2f, 0.49 for
logf and 1.02 for powf. A forced-Q240 random atan batch measured 6.75 microseconds.
These are throughput samples under concurrent load, not latency bounds or costs
on every platform. Engine tick cost, full service replay and gameplay performance
remain unmeasured.

The [component replay table](tracks/bf2/retail-seams.csv) describes field access,
clock/global inputs, inspected virtual slots and remaining fixture work. Accessors
compile with production definitions and use real component methods. `AmmoState`
requires a nonempty magazine vector. `FireDelayFixture::owner()` and
`ownerTemplate()` expose its real weapon, and `componentTemplate()` exposes the
fire template for origin replay. `multi_fire_state.cpp` constructs a real
MultiFire component with borrowed barrel objects and invokes its real private
barrel-origin method. `ProjectileLifetimeFixture::objectTemplate()`
exposes its real projectile template. The node argument observer can be reset
and counts calls since reset. Reset it after initial physics setup. These seams
do not establish gameplay reach or retail equivalence without replay.
`component_callbacks.h` supplies typed, test-controlled responses for cooling's
game-logic server query, linked-ammo writes and replenishing ability queries.
Every unrelated virtual call diagnoses and aborts. The replenishing fixture owns
its real template/component; the test sets magazines and template fields with
the existing typed accessors. The cooling fixture restores the previous global
game-logic pointer on destruction. Full player/pose/target orchestration remains
outside these narrow callback fixtures.

`launchThrown` invokes the real private launch, including `FireComp::launchProjectile(-1)`.
For replay of its post-launch arm, use the real template with batch size zero,
preseed `getFiredProjectiles()` and supply a frame through the virtual origin query.
The base returns its actual refusal in that configuration; the existing projectile
still receives the tail's node calls. `setThrownStrength` exposes ELF +0x12C and
`setThrownProjectileSeed` supplies the projectile's +0x10 word, which the caller
restores before teardown. `ProjectileLifetimeFixture` observes positional and
rotational speed arguments before the real node clamps them. Template setters
supply random rotation +0x98 and starting rotation +0x9C..+0xA4. All three images
mask the initial seed's high bit (ELF 0x0826FA67; client PE 0x0061032E;
dedicated PE 0x005AF4EE). The native arm draws twice from a local copy, rounds each
`ceil` argument to binary64 and never writes the projectile's seed back.
The recoil state access reads/writes +0x6C/+0x70 through real
`WeaponBasedRecoilComp` construction; its default template has nonpositive +0x0C
and bypasses force in that timer fixture. Force callbacks and camera recoil state
are independently exposed by the seam. Its `RefillPlayerFixture` already supplies the
player's +0x230 callback and observes `(tick, false)` through the weapon fixture.
These component assertions have compiled; their required sandbox execution has
not succeeded.

The native dedicated tracked-turn arm stores its speed threshold before querying
physics, then reloads the friction sum/count and template acceleration. It keeps
`(rotationRatio * acceleration) * (sum / float(count))` extended until the signed
turn store, and adds all three lanes of Vec3(0,turn,0). The `tracked_friction`
replay seam accepts pre-query and post-query field snapshots with their ELF
offsets and calls the same ratio and composition helpers as `Engine::handleUpdate`.
It exposes the stored ratio, threshold and turn, final vector and the speed/get/set
node call order. The original guard compares maximum rotation X with zero: the
earlier zero load survives the three angle comparisons on the x87 stack.
The surrounding engine update, contact/input gates and a real physics callback
remain outside this seam.

The replay projectile fixture observes `postMessage` arguments before forwarding
to the real queue and records node speed before the real clamp and snap. Its fire
fixture provides real event and animation-template managers through destruction:
`AnimatedBundleTemplate` calls its animation-template manager's +0x10 slot
with its +0x184 and +0x188 fields when +0x180 is clear, even for an empty template.

Stream overloads alone do not establish a console argument's type. `ObjectTemplate.engineType`
uses integer extraction and formatting (ELF `0x8784DA0`/`0x8784A90`, BF2.exe
`0x577278`/`0x439A64`); `EngineTemplate::makeScript` uses the separate named
`EngineType` writer (ELF `0x82A3C10`, BF2.exe `0x650AE0`). `ammo.ammoType` and both
`events` properties also retain integer conversion. The original server's `AmmoType`,
`AmmoBar`, `CrossHairType`, `ControlPointType`, and `TriggerType` readers have no direct
callers in that image; their legacy text forms do not add accepted words to those integer
bindings. `setToolTipType` and `setHeatBarType` do call enum readers (bindings at ELF
`0x8660FF0`/`0x87892A0`, BF2.exe `0x535F81`/`0x578150`), and both are set-only
commands with no formatted result.

`ObjectTemplate.accumulate` parses and formats a Boolean around its float accessors
(ELF `0x08789F20`, `0x0878A0F0`, `0x08789C30`).
`ObjectTemplate.remoteEngineInput` instead uses integer extraction and formatting,
with the inclusive range 0 through 64; it does not accept the input-name vocabulary
(`0x08793170`, `0x08793340`, `0x08793130`).
`ObjectTemplate.animation.loopingFire` parses a float, converts nonzero values to
true for its Boolean setter, and formats its Boolean getter as a float
(`0x085EDEB0`, `0x085EE020`, `0x085EDC50`).
The combat-area `addVehicleDamage` and `addVehicleTimer` commands use the
`VehicleCategory` reader, accepting names such as `VCAir` and `Sea`
(`0x0854F510`, `0x0854FA70`). The dedicated image also registers
`renderer.listScreenModes` and `renderer.screenMode`; both are inactive
(`0x087B7040`, `0x087B73B0`), so normal command dispatch never calls their null receiver.

`VehicleCategory` conversion writes directly into the persistent console argument: empty
and unknown tokens replace the previous category with `VCNoVehicleCategory` even when
the stream reports failure. Combat-area bindings register with `ModuleGameLogic` and its
original list `0x08ACC02C`, together with the gameLogic, player, reservedSlots and admin
commands. Module initialization completes before `server/Init.con` executes.
`GameLogicConsole.cpp` owns this list in the original registration order,
interleaving gameLogic, admin and combat-area bindings.

The null nametag manager shares only the `INametagManager` prefix with the renderer.
Its own destructor and four tail methods remain on the concrete null class; they do
not extend the renderer interface. `IEngineTemplate`, by contrast, is a real secondary
interface queried with id `0x8C230`; helicopter engine lookup dispatches its type getter
through that adjusted receiver.

The dedicated ELF also defines the full `EffectBundle` runtime, including the material
vector getter. Those bodies compile in both images, even where dedicated factories
select a different product. The independent Memory image follows the ELF on Linux:
`pthread_self` identities, an unconditional-abort error callback, and no chunk-pool
activation: its main-thread identity remains zero and allocations use the CRT heap.
The pool bodies remain available for direct tests. Other platforms
follow the PE's continuable-error flow: Windows keeps its thread id, message box and
conditional fault; macOS keeps its numeric thread-id API and reports to stderr before
the conditional fault. No game image links the Memory image.

The ELF dedicated `BF2Window` is a standalone class with a destructor, `open`, `resize` and
`toggleFullscreenStyle`; it has no `Window` base or handle setter. Its methods have no
effects and `open` returns true. The client keeps its stateful `Window` base, using the
same recovered `open` and `resize` names for the engine-specific methods.
No `BF2Window` implementation or vtable is attested in the Windows dedicated PE. Its engine
initializes the window field to null (0x403FA7), while its message pump retains a
null-guarded focus call through slot +0x08 and input-manager update through +0x18
(0x401350..0x401371). That image uses a `Window` pointer for this field/accessor;
the source-level type is inferred from the surviving dispatch, not an attested
dedicated `BF2Window` inheritance relationship. Client declarations stay unchanged.

`FileManager` resolves loose paths and mounted archives. The working directory, mod path,
archive order, and level directory all affect lookup. Diagnose a missing command or resource
at its registration or loading boundary before adding fallback behavior. Python game modes
use the embedded interpreter and native bindings; a fixture that bypasses those scripts
does not validate production content loading.

The following inspection and administration commands are registered in both client and
dedicated images. Game-logic commands require a live game logic; message commands also
require its voice-message owner. Player edits require an active player.

| Commands | Arguments and result |
| --- | --- |
| `game.lockFps`, `game.allowToggleFullscreen` | Access-level-1 properties in client and dedicated images. Dedicated initialization sets the frame lock to 60; positive writes replace it and nonpositive writes are ignored in dedicated mode. Client mode converts nonpositive writes to zero. Fullscreen permission starts false and accepts Boolean writes; it does not toggle the display itself. Both properties require a live engine. |
| `pythonHost.sendCommand` | One command string and up to eight optional strings; dispatches Python event `ConsoleSendCommand` (33) as `(command, argsTuple)`. Omissions are empty strings; only trailing empty arguments are trimmed. Access level 2; returns Boolean true even when no handler runs. |
| `squadManager.changeSquadName` | Squad name and Boolean; returns void. Renames the local human player's squad; an absent local player or squad manager does nothing. The Boolean is accepted but ignored; the manager receives false. A refused rename posts HUD event 15. Access level 2, category 0; requires the global game and a live player manager. |
| `squadManager.listSquadMembers` | Team and squad integers; returns members in player-manager order as `id:<id> <name>` lines, each ending in a newline. Access level 2, category 0; requires the global game and a live player manager. |
| `squadManager.listSquads` | Team integer; returns existing squad IDs 0 through 7 as `id:<id> <name> is private.` or `id:<id> <name> is public.` lines, each ending in a newline. An absent squad manager returns an empty string. Access level 2, category 0; requires the global game. |
| `gameLogic.getTeamLanguage`, `gameLogic.getTeamName` | Team number; returns the configured string. |
| `gameLogic.defaultLevel` | No argument reads the name; one string sets it. |
| `gameLogic.setKit` | Team, kit type, kit template, soldier template. Types accept `KTMedic`, `Medic`, or `5` (the seven stock types); unknown tokens select the no-kit sentinel 13. |
| `gameLogic.teleportTo` | Slash-separated position; moves the local human player's controlled vehicle and resets its cached physics node when present. Requires `GSIsServer` and live game logic. |
| `gameLogic.teleportCameraTo` | Slash-separated position; moves the local human player's current camera object. Requires `GSIsServer` and live game logic. |
| `gameLogic.getNumberOfTickets` | Unsigned team number; returns current tickets for team 1 or 2, or zero for another team. Requires `GSIsServer` and live game logic. |
| `gameLogic.messages.playRadioMessage` | Team, message name, voice name, filter name; returns the message result integer. |
| `gameLogic.messages.playHelpMessage` | Help key; returns the message result integer. |
| `player.pickup` | Item template name; adds it to the controlled soldier on a server. |
| `player.moveTo` | Slash-separated position; moves the root vehicle on a server, or returns a refusal string. |
| `Player.create` | Player class name and player name; creates with automatic ID `-1`, returning the player pointer. |
| `Object.template` | Read-only template pointer of the active object. |
| `ObjectTemplate.writeBinary`, `ObjectTemplate.readBinary` | One filename; accepted no-ops, as in the shipped game. |
| `kitTemplate.getType` | No arguments; returns the active AI kit's `KTSpecops` through `KTExtended6` token. Out-of-range values print no token. |
| `squadManager.joinSquad`, `leaveSquad`, `makeMeCommander`, `popNextCommanderApplicant` | Join/leave take a squad integer, commander promotion takes no argument, and popping an applicant takes a team integer. All return void and require the global game. |
| `pythonHost.reinitialize` | Resets game logic, shuts down Python, initializes it with its saved minimal/full mode, then initializes the current map's game mode and admin module. Returns Boolean success. |
| `kitTemplate.active`, `getStrategicStrength`, `getBattleStrength` | Select/read the active kit name; the two indexed strength queries advertise int results but discard them and return empty text in both retail images. |
| `aiCheats.code` | One string, string result; registered but inactive because the shipped single-player console getter always returns null. |
| `gameLogic.togglePause`, `reset`, `refreshTriggerables`, `becomeSquadLeader` | Pause requires `GSIsServer` and access 1. Reset requires the logic's virtual `isServer()` result; refresh requires live logic. Leadership takes a Boolean and returns the squad manager's Boolean result. |
| `gameLogic.hitIndicationThreshold`, `feslEnvironment`, `setAirMouseInverted`, `setAirMouseSensitivity`, `defaultTimeToNextAIWave` | Unranged threshold/sensitivity/wave float properties and an integer FESL property. Air inversion is a one-Boolean command, not a property. Require live logic. |
| `gameLogic.remoteCommand` | One to five integers, with omitted trailing values zero; returns the logic's Boolean reply. Requires live logic. |
| `gameLogic.outputPlayerStats`, `spawnPlayers`, `spawnAtCameraPosition`, `timeToNextAIWave`, `roundNr`, `spawnObjectSpeed` | Unranged server properties: three Booleans, two floats, and a one-based integer round number. Require `GSIsServer` and live logic. |
| `gameLogic.damageForBeingOutSideWorld`, `timeAllowedOutSideWorld` | Server float properties whose shipped setters ignore their input and whose getters return zero. |
| `gameLogic.teleport`, `printCameraCoordToConsole` | Server commands with no arguments. Teleport copies the current camera's complete transform to the local vehicle, then resets its cached physics node. The coordinate command reads the free-camera transform and extracts rotation but emits no text in retail. |
| `gameLogic.getDefaultNumberOfTickets`, `getTicketLossPerMin`, `setNumberOfTickets` | Unsigned team query returning unsigned default tickets or float ticket loss; setting current tickets takes two unsigned arguments and uses the score's signed clamp. Only the setter requires `GSIsServer`. |
| `player.isAlive`, `team`, `spawnGroup`, `setFov` | Active-player Boolean/integer properties; team writes pass false to the verification flag. FOV takes two floats and returns void. |
| `reservedSlots.configFile`, `reservedSlots.load`, `reservedSlots.save` | Read/set the filename, load its console script, or save the current list; load/save return Boolean results. |
| `reservedSlots.addNick`, `reservedSlots.removeNick`, `reservedSlots.clear`, `reservedSlots.list` | Add/remove one nickname, clear, or return newline-separated nicknames. Administrator access level 1. |
| `sv.maxConnectionType` | No argument reads the connection-class name; one name sets the ceiling. Names are case-sensitive: `CTConnecting`, `CTModem28Kbps`, `CTModem56Kbps`, `CTCable128Kbps`, `CTCable256Kbps`, `CTLanT1` (values 0 through 5). Unknown names, including numeric tokens, select 6 and print `CTNumTypes`. Administrator access level 1. |

The legacy console reports argument limits as
`Too few arguments, the min no of arguments is N!` and
`Too many arguments, the max no of arguments is N!`. Read/write and set-only
properties instead reject multiple arguments with `Properties only takes one argument!`.
Refusals return error status 2. `quit` and `exit` invoke the optional exit callback
and return status 0 with `*** Game will exit! ***`, including when no callback is installed.
Conditional commands retain the shipped expression, argument-count and duplicate-`else`
diagnostics; `run`/`include` without a filename report their shared argument requirement.

Template queries `ObjectTemplate.getPosition` and `getRotation` return a child transform
as `Math::Vec3`. Their optional integer index defaults to the Bundle template's shared
child selection; an invalid index returns zero. `ObjectTemplate.pcoId` edits the camera
template's position ID. `isOvergrowth` dispatches the SimpleObject template's inherited
virtual accessors, whose base implementation ignores writes and returns false.

Engine heat, tracked-turn amplitude/offset and sprint damping properties store their
values without clamping. `setHeatBarType` preserves the shipped parser's inverted string
comparisons: `R` or `r` selects 5, and other tokens select 4. Spring fixation commands
take `Math::Vec3`; ForceObject's `rotationalForce` property uses the spelling `Vec3`.
`Sound.startEngines` reads or writes the shared Boolean engine-sound flag, independently
of the active template; writing it does not initialize or play a sound.

The six `effectTweak` commands require an active live object whose template class is
exactly EffectBundleTemplate. Five forward one float to every particle instance's
alpha, emission, emission-speed, age or start-age setter. `setSoundIntensity` writes
the bundle's intensity, clamped to zero through one. AirDraft's
`alignEffectTransformation` and Wheel's `emitDirectionZFromSpeedDof` are separate
class-gated Boolean template properties.

For example, `sv.maxConnectionType CTCable256Kbps` in `serversettings.con` sets the
ceiling to class 4. Query `sv.maxConnectionType` to read the name back. Teleport commands
need a local human player; a headless server normally has none, so they leave the world
unchanged there. Camera teleport uses the current camera, including a vehicle camera.

`pythonHost.sendCommand` requires the host pointer and an already running interpreter.
The host's normal initialization and round-state gates still decide which handlers run;
its Boolean reply does not report whether a Python command succeeded. The stock
`bf2.stats.fragalyzer_log` handler accepts `pythonHost.sendCommand falog 1` to enable
Fragalyzer logging for the current round, or `falog 0` to disable it. With that handler
initialized and the round playing, the Python output reports the logging state and
announces its chosen log filename when enabling.

`pythonHost.reinitialize` requires the host pointer, a live game logic, a valid current map-list
entry and server settings. It is not a startup command. The host retains the borrowed Python
host module and player-conversion callable until shutdown, as the retail reference ownership
requires. The content-free console checks exercise minimal-mode reinitialization and its
game-mode/admin refusal paths; they do not establish full game-mode reload or gameplay.

Reserved nicknames load during `GameServer::init` from
`<GSModDirectory>/settings/reservedSlots.con` (normally `mods/bf2/settings/reservedSlots.con`),
resolved by the virtual filesystem. `+rsconfig <file>` overrides that filename. Each file
line uses `reservedSlots.addNick "Nickname"`; `reservedSlots.save` writes that same syntax.
After initialization, an administrator can read `reservedSlots.configFile` and
`reservedSlots.list` to verify the selected file and loaded names. Loading merges with the
current list; clear it explicitly before reloading if replacement is intended. Addition and
reservation checks strip everything through the first space as a clan prefix; removal uses
the stored spelling exactly. Matching and duplicate suppression are case-sensitive.

The shared console catalogue includes these settings and inspection commands in both game images:

| Object | Commands and properties |
| --- | --- |
| `Console` | `workingPath`, `echo`, `echoErrors`, `maxLineSize`, `maxHistorySize`, `maxCommandHistorySize`, `useRelativePaths`, `allowMultipleFileLoad`; `listVariables [prefix]` (default `v_`), `listConstants [prefix]` (default `c_`), `run <file> [arg1..arg4]`, `bindKeyToConsoleScript <1..12> <script>`; registry reflection through `getArgumentTypes`, `getEnumName`, `getRange`, `getReturnType`, `getDelta`, `hasBundledType`, `getTypeDescription`, `isDynamic`, `isSetGet`, `hasRange`, `getCategory`, `getActiveMethods`. |
| `FileManager` | `addPath <path>` makes the path the first search/write path; `fileExists`, `deleteFile`, `moveFile <from> <to>`, `copyFile <from> <to>`, `mountArchive`. Copy forwards the shipped `true` third argument; the POSIX filesystem refuses an existing destination and creates a hard link. |
| `InputDevices` | `setInvertAxis <device> <axis> <bool>`, `setAxisScale <device> <axis> <float>`; unavailable devices return false. |
| `ObjectTemplate` | Particle `nearCullingEnable` (ordinary sprites only) and `isStaticSystem` (sprite, mesh, trail and NSA systems), access 2/category Emitter. `setToolTipType <name>` uses full `TT*` or short case-sensitive names; unknown tokens, including numeric tokens, select 22. `vehicleCameraShake` accepts `CstNoShake`, `CstExplosion`, `CstMachinegun`, `CstHitShake`, `CstDieShake` and decimal -1..3. `grip` accepts eight `PGF*` bit names, their `c_` forms and numeric normalization; its published range remains 0..7 without clamping. `zoom.changeCameraViewMode` and `zoom.startCameraViewMode` accept `CVMFirstPerson`, `CVMInside`, `CVMNose`, `CVMChase`, `CVMFrontChase`, `CVMFlyBy`, `CVMTrace`, `CVMExternTrace` and single-digit numeric normalization. `listTemplateClasses` lists registered classes. `getTemplate [index]` returns a bundle child's template name, defaulting to the child selected by `addTemplate`/`setActiveTemplate`; invalid indices return empty text. `getHeatBarType` requires an engine template and advertises an int result, but retail publishes no value. |
| Inspection | `physics.listProperties`; `CollisionManager.getNameOfObjectInFocus`, `identityRotateObjectInFocus`, `buildDebugCollisionMeshes`; `Object.setAsSkyLight` (lights only), `Object.getLightSourceMask`, `Object.addAbsolutePoint` (area templates only, no arguments; appends negative absolute x/z and creates a marker when `DirectionArrow` exists); `Player.listPlayerClasses`; `Terrain.refreshTerrainSampling`; `Editor.getActiveObjectTemplate` and `Editor.getActiveObject` return borrowed name/pointer proxies. |

Special Forces templates also expose `ObjectTemplate.MaxZiplineLength`, `EntryRadius`,
`collisionStartRadius`, `heightOffset` and `distanceCannotEnter` on zipline templates;
`ropeScaleFactor` on zipline-rope templates; and `MaxRopeLength` plus integer `NumberOfLinks`
on grappling-rope templates. These shared properties feed the existing placement, entry,
link scaling and rope initialization paths. Content's `setMaxZiplineLength`, `setEntryRadius`,
`setMaxRopeLength` and `setNumberOfLinks` spellings use the console's existing `set` aliases.
`ObjectTemplate.shakeFactor` writes the player-control template value read by
`PlayerControlObject::getShakeFactor`. These properties have access 2/category 15.
`ZiplineTemplate::setZiplineSoldierHeight` also updates the shared Vars handle
`zipline-soldier-height` before its own member, so existing riders see the new height.

`Console.isDynamic` reports the binding's stored flag, independently of its activity,
method/property kind and result publication (ELF `ConsoleObjectBaseImpl::isDynamic`
`0x83BE9A0`, reflection `0x84FEAE0`). Void methods such as `Vars.set` and
`ControlMap.create` report zero. Returning methods select the flag separately:
`InputDevices.setAxisScale` reports zero and publishes its Boolean result;
`FileManager.copyFile` reports one. The dedicated-only `bf2Engine.hostServer` advertises a Boolean
return type but discards the result (`0x8576B10`).
`Game.lockFps` is an access-1 integer property in every image, gated by the engine;
it calls `BF2Engine::setLockFPS` and `getLockFPS`. The dedicated images register it
under Game too (ELF defaults `0x08571937`, dedicated PE defaults `0x00759920`).

Several template classes register the same console spelling independently. Lookup selects an
active receiver: frame width/height use decal, sprite, trail and non-screen-aligned particle
registrations (ELF `0x86CE0C0`, `0x86FDA50`, `0x8700800`, `0x87035B0` for width);
fire-deviation properties select SimpleDeviation or SoldierDeviation components
(`0x85DCCD0`, `0x85E4090` for maximum). `animation.animateOnZoom` requires
DefaultAnimationCompTemplate (`0x85ED250`). FreeCamera FOVs, obstacle damage, air-draft engine
names, Item teams, PCO IDs and sound filters, and the separate PCO/Ladder seat-animation and
Wing/Force start-delay registrations retain their own receivers and storage. Frame setters
refresh the renderer descriptor after the write only if it remains attached; getters require
one (`0x8213620`, `0x8213670`, `0x8205B60`, `0x8205BB0`).
`ObjectTemplate.list [prefix]` forwards to the tool administrator's `listTemplates`
(ELF `0x88099B0` → `0x832ABA0`; BF2.exe `0x717B2A` → `0x732300`), preserving
case-insensitive prefix matching and registry order in both images. Each registers it once
in ToolObject, independently of the world module's template-name property. The client
comparison calls `0x431190` → `_strnicmp`; the server calls `0x83D0580` → `strncasecmp`.

Ranged template properties publish numeric bounds even when their values use enum
names. Input-map bounds are 0..64, including the unknown-name sentinel; physics
types and projectile target/trigger types are 0..4, replenishing types 0..2,
target systems 0..6, vehicle categories 0..3 and control categories 0..4.
`execute` requests clamping (`0x83BE630`); the range hook's false arm leaves the
argument unchanged. Soldier `sprintLimit` and `seek.directionBonus` clamp to 0..1,
and `recoil.recoilGraphExponent` to 0..10. Their ordered float comparisons retain
NaN (`0x85BE430`, `0x8614A10`, `0x85EAC50`). `Object.layer` clamps to 0..20
and reports delta 1 (`0x87EB070`, `0x87EB0B0`). `Object.absolutePosition` instead
reports Vec3 bounds -4096..4096 and delta 0.001 on each axis but does not clamp
(`0x87E73C0`, `0x87E7900`, `0x87E78F0`). These are console ranges; the target
setter can have its own behavior as well.

`ObjectTemplate.target.connectionEffectOnlyWhenZoomed`, `target.useCameraDirectionToTarget`
and `target.sendVehicleLockWarning` advertise Boolean arguments, but their console SET
arms always enable the flag, including for `0`. They do not read the parsed argument
slot. GET reads the stored flag. The ELF executors (`0x85F0740`, `0x85F0BC0`,
`0x85F1040`), client PE (`0x518F96`, `0x5190AA`, `0x5191BE`) and dedicated PE
(`0x49A810`, `0x49A9C0`, `0x49AB90`) agree. This behavior belongs to the console
bindings; the typed template setters still accept either Boolean value.

Player-control templates expose `ObjectTemplate.seatPosition` and `seatRotation` as
Vec3 properties (access 2/category 15). Rotation writes preserve translation; the rotation
getter retains the shipped cache initialized by its first call, even across templates.
The same category exposes `listenerObstruction`, `groundContactVolume` and
`damagedAmbientSoundLimit`. All three clamp writes to 0..1; PE maps NaN to zero,
while ELF retains it, and both preserve signed zero. Listener obstruction is read by
the local occupant's environment and soldier sound; the damaged limit selects the
damaged ambient sample by the root object's health fraction. In the client image,
a root vehicle outside runtime dedicated mode allocates its ground-contact sound
carrier only above `FLT_EPSILON`, then discovers its drive wheels. The dedicated image
does not allocate that carrier. Stock HMMWV and Vodnik templates author ground volume
1 and obstruction 0.45/0.4; the AH1Z authors obstruction 0.5 and damaged limit 0.15.

Wheel feedback and suspension projection have separate arithmetic paths based on the
inspected operation order and float stores (`ResponsePhysics::addFrictionNew`: BF2.exe `0x6E4D90`, dedicated PE
`0x699880`, ELF `0x836B4A0`; `solveImpulse`: `0x6E6C80`, `0x69AEE0`, `0x8365AE0`).
Torque and gear interpolation and differential RPM return their retained ST0 values.
The chosen native `EngineValue` type retains wide returns only in dedicated images;
client getters return plain float. Engine getters and their callers are in the same
image; none of these calls crosses the AI library boundary. Device-free fixtures
cover selected contacts and engine calls. Dedicated precision paths require their
dedicated fixtures; client checks alone do not validate those widths or full wheel behavior.

`Object.setTeam <int>` is an access-2/category-0 static method for the active object
only when its template is an object-spawner template. It dispatches the live spawner's
`setTeam`; the separate `Object.team` property initializes both its start and live team.
`LocalPlayer.firstCommanderSelectDelay` and `commanderSelectDelay` are access-2/category-0
dynamic float properties, available only with `GSIsServer` true and a published squad
manager. They keep the first/subsequent election defaults 15/10 and accept raw values
without clamping. These bindings are shared by both game images.

`ObjectTemplate.respawnDelay` has separate receivers for destroyable objects, dynamic bundles
and destroyable-window bundles. `GameLogic` copies their values into spawners; the dynamic
bundle's default `-1` selects no respawn. Window state updates also read their template delay.
The dynamic-bundle binding has category 14; the window binding has category 0.

`ObjectTemplate.LightAffectionFactor` accepts sprite, mesh, trail and non-screen-aligned
particle templates, excluding emitters. It forwards to the renderer descriptor and then
refreshes derived state, which selects the authored factor or the light manager's default
for negative values. Its access is 2/category 19. Special Forces tear-gas effects
author `0.2`; underwater effects author `0`. The setter tolerates an absent renderer
descriptor; the getter requires one, including in a dedicated image.

`Console.run` returns the script-open status as one Boolean byte; script output is discarded.
The particle flags forward to renderer descriptors: near culling drives the sorted sprite
collector's distance/age fade and alpha rejection; static systems enable initial simulation
prewarming. Additive collection keeps its separate shipped behavior. The flags do not create
renderer descriptors in a dedicated image. `HeightmapCluster.compileWaterMeshesIntoHeightmap`
refreshes the object grid, bakes every sector in row order, then clears collision on the
collected water objects. It requires a cluster with every sector populated.

The legacy `ParticleTemplate` distribution setters retain the dedicated ELF behavior
(`0x820B6B0..0x820BC10`): lifetime and size normalize their endpoints and disable relative
sampling, gravity resamples its cached physics value, and clearing curve keys regenerates
after each removal. The console's whole-distribution assignments are separate paths.
`ParticleSystemBase` forwards transforms and root start/stop messages to its renderer instance.
Its dedicated parent-removal path stops at `particle-parent-instance-removal` until
`EffectBundle::removeParticleSystemInstance` is included in that image. The mesh, sprite,
trail, emitter and non-screen-aligned world subclasses ask `ParticleSystemManager` to create
an instance from their template's renderer descriptor; an absent manager leaves the instance
null. Their destructors only tear down the base, and dedicated template factories still return
null, as in the original ELF.

`EditableDecal` creates a renderer client through `DecalManager`, submits its descriptor and
visual transform at initialization, and resubmits only when the client contains no decals.
Visual updates mark it visible. Destruction releases the renderer client before destroying
the world object, retaining the pointer; its C++ destructor performs no second release.
`bf2_fx_sound_check` covers these constructor and lifecycle contracts with synthetic managers
and checks the emitter distribution setters and per-key curve regeneration without content.

`SimpleSoundTemplate` is a script-list helper, separate from `SoundObjectTemplate`.
The dedicated ELF's load, release and reload methods do nothing; serialization still resolves
the defining template's directory, preserves list order and rejects short writes. World
`EditableEnvMapObject` shares its TU with the renderer environment-map objects and uses their
full virtual declarations. Its updates preserve the renderer's entry-count gate and the
discarded `1.0f` argument. `EnvMapTemplate` continues to return null from its factory in the
dedicated image. `bf2_fx_sound_check` exercises content-free distributions, curves, script
formatting and particle lifecycle calls; it does not establish renderer output or gameplay.

The dedicated image registers the HUD-component, input-map, typed settings and sound
console bindings present in the ELF, including bindings whose current receiver is
absent. Activity checks still select the target at dispatch. Sound commands use the
real null sound facade/engine on a dedicated server. Registration metadata can be
compared with the ELF per original translation unit using
`tools/tracks/console_registered.py` and `bf2_console_registration_dump`; the dumper
only inspects static registrations and must use the offline server sandbox on macOS.
The comparison checks metadata, multiplicity and registration order within each
original list against ascending ELF instance addresses, reporting every original TU.
`bf2_ledger.py --registered <manifest.tsv>` enforces those checks during regeneration.
`console_registered.py --source-order` is a separate static diagnostic of declaration
order within each reconstructed file; it does not establish order across files or
replace a compiled dump, and ambiguous source sites remain unverified.

Both order reports include `n - LIS`, the minimum number of bindings that must be
removed and reinserted to obtain the original order. Member spelling remains case
sensitive when comparing duplicates. CMake orders the three contiguous Physics parts
as BasicPhysicsSystem, HeightmapConsole and CollisionManager. `PhysicsModule` publishes and
withdraws those lists in that order; the compiled audit joins them before comparing the original
44-entry ELF list. The original insertion at `0x0884614F..0x0884616E` appends at `end()`.
Console object normalization changes only the first character, preserving internal case.
The IO, Game,
GameLogic, BF-template and Fx lists each have one owning translation unit again:
`IO/Module.cpp`, `Game/Module.cpp`, `Game/GameLogic/GameLogicConsole.cpp`,
`Game/Objects/Game/ModuleWorldObjTemplGame.cpp` and
`Game/Objects/Fx/ModuleWorldObjTemplFx.cpp`. Their static declarations follow
ascending ELF instance addresses, without sorting or initializer priorities.
IO, Game and GameLogic each publish and remove one shared list at module init/close.
The Game list retains the existing internal `menu.swiffHost` key so that literal
binding arguments stay unchanged; the key is not a public console object name.
The older Game-list accessors are compatibility aliases of the entire list;
register `moduleGameConsoleObjects()` once. Registering two aliases would duplicate
the list. Production module initialization uses only the owning accessor.

The client's Game list puts the 356 retail client-only bindings before the 94
shared bindings, following BF2.exe's CRT entries `0x00841837..0x00843FE5` and
constructor insertions into `0x0098913C` (registered at `0x004107D2`). MenuTeam
is interleaved within the profile settings sequence. The two existing chosen
tutorial-option commands retain their position between GeneralSettings and
HapticSettings; they have no retail counterpart. Client bindings remain under
`#if !DEDICATED`. Compiled metadata checks establish static registration, not
production startup or gameplay.

Legacy `OldConsole::handleCommand` retains the recording arm at ELF
`0x08440387..0x08440565`, BF2.exe `0x0069F1DB..0x0069F266` and dedicated PE
`0x00651D6E..0x00651DF9`. While the level's recording flag is set, it appends the
original input string, counts nested `while`/`endWhile` tokens and suppresses body
dispatch. The outer `endWhile` falls through to ordinary dispatch. These three
OldConsole bodies contain no loop-start or replay handler; reset clears the flag.
The separate `console::Parser` implements loop recording and replay (`0x0845B380`);
copying that behavior into OldConsole would change retail behavior. OldConsole's
existing interim redirection, comment/conditional state, tokenization and dispatch
differences remain outside this recovery. Its legacy `var`, `const` and `return`
keyword arms are still absent; unknown-command text/status and repeated virtual
query counts also differ. The recording check does not claim those paths are recovered.

Dedicated normal-distribution callers retain `Random::getNormal`'s extended x87
return through subsequent arithmetic and narrow at the original stores. Relative
samples narrow before drawing their sign. Projectile lifetime adds launch time
before narrowing, fire delay clamps/multiplies before integer conversion, and emitter
intensity retains the sample through its curve products. Client samplers follow
BF2.exe's single-precision arithmetic and sign-draw order. The native carrier shares
the original process-wide cached float with the public float API. Native `log`/`logf`
results follow the fixed value policy above, with each observed spill retained;
identification of the installed retail libm remains unverified.
`Code/Tests/retail_seams/effect_bundle_fixture.h` supplies a real
ObjectManager and real cullers for content-free bundle replay, without engine startup.
The fire-delay, projectile-lifetime, ambient-lifetime, recoil and legacy Particle samplers
also retain the ELF uniform intermediates. Their exponential arms preserve each
site's `log`/`logf` return spill before the extended product. Dedicated MSVC arms
retain the dedicated PE's sign-first sampling, unspilled logarithm and double
world-time subtraction for projectile TTL. Dedicated
native comparison helpers use quiet unordered tests throughout; client and MSVC
helpers preserve PE signaling comparisons.
Recoil also retains the input-index mask before its discarded random draw; both
original images mask that seed. Its client and dedicated MSVC paths draw relative
signs first, while native dedicated keeps the ELF's sample-first order.
Client exponential recoil retains `log(double)` through the multiply, matching
BF2.exe's unspilled FYL2X result before its PC24 multiply. An isolated x86
instruction model matched 4,194,300 cases; full transcendental parity is unverified.

`Code/Tests/retail_seams/sampler_fixture.h` constructs real fire, projectile and
Particle objects in content-free manager environments. Fire delay accepts the owner
seed and start-delay distribution. Projectile lifetime accepts launch time and its
distribution, and provides a real point node and material manager for attaching
ricochet or penetration components. Particle lifetime accepts the constructor's TTL
distribution and exposes its sampled field. Set `Rand.m_seed` and the `WorldPref`
clock before invoking process-global samplers. The same header exposes private recoil
calculation and raw pitch/yaw samples; construct the real recoil component from its
public template and supply an `IGame` whose input index controls its seed.
`component_state.h` also exposes the weapon recoil periods, saved position and
cumulative deadlines, and default-follow turns, speed, latches and private target
invocation. To isolate recoil timers, initialize both attachment pointers to null
and seed nonzero deadlines so the relative-frame snapshot is not entered.
Projectile fixtures accept optional position/material callbacks for checking
snapshot and repeated-query ordering; ordinary fixture calls retain real answers.
`RefillPlayerFixture` accepts only the ammo-stamp callback; the fixture weapon's
`playerAnswer` supplies that borrowed player. Combine it with `CoolingFixture` for
the `isServer` response. Construct these callbacks after `FireDelayFixture` and
destroy them first. A real `GameLogic` subclass registers event listeners and must
unregister them before the fixture's event manager is destroyed; the typed
`IGameLogic` boundary avoids those unrelated registrations. Unexpected callbacks
report their method and abort.
`deviation_table.h` exposes the lazy table guard, constructor, resulting generator
state, four initial float fields, borrowed template and table contents. The
constructor's initial seed remains fixed by retail. `normal_random.h` supplies a
setter and reader for the process-wide valid byte and cached float, including the
retained float while invalid, so cached-deviate table tests can set their initial state.
`ricochet_random.h` and `penetrate_random.h` expose the file-local draws and attached
component construction. Their production methods reseed from `tick % 1023` and keep
separate static streams. The seams expose all four reductions, both raw draw floats
and deviations at the ELF's extended width. Native dedicated vector sums keep
`(row0 * deviationA + row2) + row1 * deviationB`, with ricochet's first X partial
stored as float. PE paths store each vector addition. All these targets, including
the EffectBundle fixture, take
compile definitions and options from `bf2_engine_objects`; link seam archives before
`bf2_recovered` so the production symbols and exposed file-local state share one TU.
The generator checks do not validate subsequent normalization, cross products or
complete ricochet/penetration trajectories.

The live `Object` light properties (`direction`, `scale`, attenuation ranges, `color`,
`HDRIntensity`, cone angles and `fov`) require an exact LightSource runtime class.
`absolutePositionSecondary` exposes vector bounds of -4096 through 4096 and a 0.001
delta for display, but never clamps input. `rotationSecondary` stores its vector directly.
The object flag properties update the active object's set/clear masks; recursive flag
commands include the root and all descendants. `Object.initGrid` selects the object manager,
independently of the active object, as does `ObjectManager.drawStats`.

`Player.list` returns names in registry order with trailing newlines. `Player.saveAll` uses
`level/players.con` when its optional filename is omitted and returns the save status.
The active player's `name` is read-only; `isAi` and `isNetwork` edit the existing player
flag pairs. `vehicle` resolves an object name or `id<n>` and assigns input ID -1;
`setVehicleWithInputId` accepts the input ID explicitly and returns the assignment status.

`physics.wind` preserves the shipped split storage: its setter writes one vector while
its getter retains the zero vector. Collision-manager commands require the singleton and
forward to its typed interface. `drawOnlyRoot` accepts a float, with zero clearing the flag
and nonzero setting it; the other draw switches accept Booleans.

`PointPhysicsNode::updatePositionalDragSimple` scales and stores velocity before querying
wind, then applies the resulting drag acceleration at the zero point through the virtual
physics interface. The console fixture changes velocity from its wind callback to check
that ordering; disabled nodes query neither wind nor acceleration. This checks the helper
without running a world simulation.

The tool administration catalogue also exposes the original Object, ObjectTemplate and Editor
save/load, inspection, preview and layer commands. Optional object/template proxies select the
active cursor; the explicit forms parse names through the same proxy converters. Object saves
default to `level/Objects.con`, template saves to `object/ObjectTemplates.con`, and loads use
`level/` and `object/` respectively. `saveTemplateTreeStructure` returns an integer status.
`deleteAll`/`deleteAllObjects`, the active-cursor setters and `saveTemplateToFile` retain their
advertised result types while publishing no value. Both original `Editor.createNewLayer`
registrations are retained. Layer rename/removal preserve the original stale active cursor.

`Editor.saveVehicles` edits the administrator's second flag byte. `Editor.ShowEntryPoints`
queries its first byte but its setter calls `setShowEntryPoints` without changing that byte.
The `tool-template-name-index` frontier stops template loads and combined loads;
`tool-used-template-renderer` stops used-template saves after the file opens;
`tool-entry-point-geometry` stops entry-point display when a marker is encountered.
Archive saves retain the shipped zero-file refusal; the deeper `tool-flat-archive-write`
frontier remains behind that branch. Quick reload commands retain the shipped "Tool removed"
error. These commands do not establish a working editor persistence pipeline.

`game.unload` requires the game's `IGame` interface and returns its unload result. The client-only
`localProfile.save` returns the profile manager's save result. `swiffHost.serverBrowserFrameSkips`
is an unclamped integer property; `loadImage` discards preload refusal and `enableScroller`
forwards a required Boolean. The tool binding fixture checks these contracts without starting
a game, including expected frontier diagnostics and aborts in child processes. Its dedicated
entry uses the offline sandbox; availability of that sandbox is required to run it.

`Code/Tests/console_bindings_runtime.py` exercises the registry, real console, loose-file
operations, enum conversions, template selectors and forwarding into typed descriptor observers.
It covers rope content aliases, shared rider height, seat transforms and their cached getter,
sound property clamps, vehicle shake reads, independent respawn receivers, spawner team dispatch,
election-delay availability and particle light write/refresh ordering across all four accepted
classes without a window or game startup. The ground-contact check copies the production
allocation tail verbatim and uses a retained null-sound observer; it exercises the guards and
real carrier constructor, not the preceding world initialization or audible output.
Receiver checks also cover every registration of the shared frame, damage, deviation, engine,
FOV, static, item-type, PCO, seat-animation, seek, visibility, sound-filter, delay, team and transparency
names, including unrelated/null templates and both identical spawn-height registrations.
`itemType` has independent ItemTemplate and GenericFireArmTemplate registrations; each
selects that template's `IItemTemplate` face and preserves the other template's value.
The ten template-flag properties from `saveInSeparateFile` through `hasRelativeOffset`
keep their shared selector and repeated active-template queries (ELF `0x087F2620..0x087F5C20`,
client PE helpers `0x00713BF0`/`0x00713C0C`, dedicated PE helper `0x006CE6F0`).
The second query supplies the receiver; nested activity queries can change the selector.
The fixture observes receiver changes between queries and selector changes during `getFlags`.
Recursive object-flag commands also keep their shared selector and two active-object queries,
including `setIsDisabledRecursive` (ELF `0x087F0830`, client PE `0x0071352F`, dedicated
PE `0x006CDC90`). The PE clear helpers capture the mask before the second query; the ELF
loads it afterwards. A callback during that query therefore has image-specific effects, covered
by the device-free fixture. The set arms load the selector after the query in all three images.
Projectile-template names, the firearm's blocked-input list, the detonator, linked-weapon,
connection-effect and target-template names, the five alternate-emitter names and the particle
emitter type copy the input string before clearing the result flag and selecting the receiver.
The value-property macro preserves that
snapshot when a receiver query changes the caller's argument. Alternate-name writes still recount
all five nonempty slots, including gaps; projectile-name writes still clear the matching cache.
The raw light-template geometry, emitter template, particle collision-effect name, air-draft and
rotor engine names and projectile trail-effect name retain the same input snapshot before
template selection, without adding a cache refresh or other setter effect.
The AI-template and animated-UV object names retain that snapshot too; the AI-template getter
returns an owned string. The detonation end-effect name also captures its input, and its assignment
preserves the cached end-effect pointer (ELF `0x086076C0`, client PE `0x0051EC3A`, dedicated
PE `0x004A3740`). The field helper therefore leaves the cached pointer intact.
Particle local/static flags, radial directions and the three random emission distributions
also capture their arguments before template selection. Distribution snapshots include the
random generator word as well as the four serialized fields; descriptor refresh behavior is
unchanged. The fixture changes the converted argument during selection and reads the descriptor
back through each console property.
Detonator, linked-weapon and connection-effect properties make a second input copy after receiver
selection in the ELF and before it in the PEs; their GET arms return a copied string.
`player.moveTo` similarly captures its three coordinates before selecting the active player
(ELF `0x0854AB90`, client PE `0x0043CD6F`, dedicated PE `0x0041CC70`); the fixture changes
the converted argument during that query and verifies that the player receives the captured value.
AI control-input properties preserve the originals' 32-bit masked shift and sign extension
into the 64-bit group mask. Thus input 32 aliases bit 0, input 63 sets bit 31 and the upper
32 bits, and `PINone` (64) also aliases bit 0. The implementation spells out those operations
without an out-of-range C++ shift; the fixture covers all ten properties, existing mask bits,
and unknown tokens that convert to `PINone`.
The live light's second attenuation range also sets its dirty flag after storing the range
(ELF `0x082B0DEC`, client PE `0x0067E0C5`, dedicated PE `0x00628025`). The fixture checks
this through `object.attenuationRange2` and verifies that the first range leaves the flag alone.
The five capped light setters query the live object's virtual name for the diagnostic, rather
than its template's name. The ELF queries before constructing the diagnostic; both PEs construct
it first. With that diagnostic suppressed, the setters still apply their caps. The fixture observes
the name query and capped result through each console binding without terminating the process.
`effectTweak.setSoundIntensity` retains its image-specific clamp: the ELF preserves NaN,
whereas both PEs select zero. The fixture injects NaN into the converted float slot to exercise
the handler without depending on a standard library's text spelling for NaN or playing sound.
The active object's `layer`, `group` and `rotation` properties query the manager twice in both
SET and GET, using the second receiver. Rotation also captures its input vector before either
query. The fixture supplies different receivers, a missing second receiver for the byte
properties, and a converted vector that changes during selection.
Emitter intensity and the four particle curves copy the entire `OverTimeDistribution` before
selecting the template (ELF `0x086D2FB0`, `0x086E9AB0..0x086EAFE0`; client PE
`0x00561DF3`, `0x0056727C..0x005676C0`; dedicated PE `0x004FB250`,
`0x00503090..0x005036B0`). The fixture changes the converted curve during selection and
checks that both samples and authored-key bits retain the captured values.
The five floating sound-property ranges retain unordered inputs instead of replacing NaN with
their lower bound. A near-zero half-volume distance stores its raw input and queries the virtual
minimum distance once before forwarding the scaled default (ELF `0x083F53F0`, client PE
`0x007E3910`, dedicated PE `0x00705340`). The PEs multiply before doubling that minimum;
the ELF doubles first. The fixture observes the getter count and forwarded value through the
null-audio interfaces and injects NaN into each of the five converted property arguments.
`Console.run` returns a string containing one Boolean byte, including a zero byte on failure
(ELF `0x0850CE40`, client PE `0x00691744`, dedicated PE `0x00644044`). It copies the
supplied strings, fills omitted arguments with empty strings and discards script output into the
shared sink. The fixture observes all five arities and both results without reading a script.
The typed settings commands `intSet`, `floatSet`, `U32Set`, `stringGet`, `boolGet`, `intGet`
and `U32Get` are registered in both client and dedicated images (ELF
`0x08518070..0x0851AA40`, client PE `0x00694686..0x0069528F`, dedicated PE
`0x00647334..0x006480AE`). Their shared fixture uses an in-memory name registry and
repository to check registered values, refusal of unregistered writes and typed getter defaults.
The 25 runtime `Sound` commands are registered for dedicated images too, as in the original ELF
and dedicated PE. Their availability still depends on the null or real sound facade and engine.
String commands capture owned inputs before receiver dispatch, engine properties capture converted
values before querying the facade, and the optional menu-sound arguments default to volume 1 and
loop false. Initialization, music and group queries continue to discard the original discarded
results. The shared device-free fixture uses typed null-audio observers to check every command;
it never starts a sound device or plays a sound.
Sound-template filename and envelope properties also capture their input before selecting the
active template; their getters retain owned string results. A typed template observer checks that
selection callbacks cannot replace the input passed to those setters.
The control-map command group is also registered for dedicated builds. Its mapping methods retain
typed argument order, omitted alternate=false and the two zero floats supplied by axis-to-trigger
mapping; map-name commands own their strings. The shared fixture observes these calls without
creating input devices. Fullscreen permission and demo playback commands retain their dedicated
registrations too. Their fixture checks the engine/client availability gates without starting an
engine or opening a window. The fullscreen-toggle command is published in dedicated builds too;
its availability gate requires the renderer pointer, whose dedicated construction is untested.
Object names, overgrowth/AI/child flags and absolute matrices capture their converted input before
selecting the active object. Player alive/spawn properties and the two FOV arguments do likewise
before selecting the active player. Template corners, mask offsets, antenna sway limits and
detonation rotations retain every vector component across receiver-selection callbacks.
Game-logic team setters own their string inputs; team getters forward borrowed references directly
to the console result assignment. Default-level and fog setters also retain their input snapshots.
Map-list filename SET owns its input and GET copies a borrowed filename. All three original
images read the map-list global directly; the fixture checks filename replacement and availability.
Console working paths, explicit variable/constant prefixes, key-binding scripts, animation-trigger
names, soldier geometry names, bundle member names, component names and heightmap filenames retain
owned input copies during dispatch. Device-free observers change the converted argument during
selection or the virtual call to check this ownership without loading scripts or terrain.
Light direction normalization enters its normalization arm for unordered squared lengths, producing
NaN components and setting both dirty flags. It sums squared X, Y and Z in that order. The ELF
retains its squared length in extended precision; both PE helpers store it as binary32 first.
The existing native numeric policy supplies extended server arithmetic and binary32 client arithmetic.
The fixture checks finite, overflowing and unordered client inputs; the extended server path still
requires runtime validation.
Seat-animation checks use the real manager's deferred registration without pumping its file-load
event. Particle and decal descriptor observers exercise typed forwarding without renderer startup.
It requires a completed macOS renderer-enabled client build;
particle-manager construction, particle collection, rendered pixels and a joined player are untested.

The client `BFGameEffector` keeps the recovered deferred material-effect consumer
(BF2.exe `0x81FC40`). The append of a copied position and two material IDs
(`0x81FCF6..0x81FD25`) is withheld at the `ai-material-effect-drain-caller` frontier
until the frame caller is recovered and validated: without a drain, production records
would accumulate for the entire session. This is an owner-requested
`[CHOSEN, not recovered]` omission; immediate effect dispatch remains live.
The consumer uses the AI update clock, checks its budget after each dispatch,
and clears the entire queue even when the budget stops the walk. Both dedicated images
have empty queue/consumer bodies. A per-frame caller has not been established in the
inspected BF2.exe or AIDLL.dll; ordinary bot reach and visible effects remain unverified.
`ServerGameLogic::uPlaying` skips ticket processing on client lightmap-rendering nodes
(`0x4E0A24`); the dedicated images retain their state/enable gate without that node test.
The rendering-node startup option remains unregistered.
`Code/Tests/ai_effect_queue_runtime.py` checks the linked client and dedicated effector
with typed material, game-logic and clock observers, including budget exhaustion,
equality, unordered clock values and copied queue records seeded through a test-only
friend. It also checks that repeated immediate effects do not allocate or grow the
queue. It calls the consumer directly and does not establish a frame-scheduling
path or audible output.

### The `openbf2` console extension

`openbf2.*` is an OpenBF2 extension, not a recovered command; no retail image defines it. It is
`[CHOSEN, not recovered]` under [issue #39](https://github.com/B2BF/OpenBF2/issues/39).
`Game/Main/OpenBF2Console.cpp` registers it from `ModuleBF2::init`.

`openbf2.addModDll <file>` loads a native module at run time: either an OpenBF2 plugin that exports
`initDll(IClassManager*)` (initialized through the same handshake as `Core/PluginDll.cpp`, a false
return unloads it) or a module that does its work in `DllMain` and exports no `initDll`, which is
kept loaded. A bare name resolves to `.\<file>` on Windows and `lib<stem>.so` on Linux. The command:

- exists only in the dedicated-server image; it compiles out of the client and editor, so a
  downloaded map cannot reach it on a player's machine;
- refuses any call dispatched from a mounted-archive script (`OldConsole::isDispatchingArchiveScript`),
  so bundled map or mod `.con` files cannot load native code. Operator callers — a loose server
  `.con`, rcon, Python, or the server console — are allowed.

A module's `DllMain` runs on load, so an integration that patches the host from `DllMain` takes
effect without an `initDll`. bf2hub is such a module: its `DllMain` patches the engine's `dice_py`
import slots (`Py_InitModule4`, `PyImport_ImportModule`) so that its `bf2hublib` and `bf2.bf2hub`
Python modules are injected when the engine registers its `host` module and imports `bf2`. This only
takes effect when the module is loaded **before** Python initialization — load it from
`ServerSettings.con` or `Init.con`, which run before `GameServer::init` calls
`pythonHost()->initialize()`, not from a map script that runs afterward.

This loader does not itself reroute sockets. bf2hub's GameSpy/master-server redirection relied on an
install-time patch of the host's import table that a runtime load does not reproduce; select the
provider with `+onlineProviderConfig` instead (see [Online services](building.md#online-services)).

## The editor

The editor targets this engine's 1.50 content contract. Its application, UI, command history,
and editing modules are new code. It shares engine code with the client and isolates
editor-specific changes in shared translation units with `BF2_IMAGE_EDITOR`.

Lightmap generation is shared renderer code recovered from the 1.50 RendDX9 image: the terrain's
light sampler (`Geom/TerrainLightSampling.cpp`), the static-mesh light sampler
(`Geom/LightmapGeneration/MeshLightSampling.cpp`) and the generator (`Geom/LightmapGeneration/`).
1.50 never creates the generator. Only the editor's renderer flavour (`BF2_RENDDX9_EDITOR=1`)
publishes the 2006 editor's `lightmapGeneration` console object over it, using the 2006 binding
names (`init`, `traceTerrain`, the settings and `light.*` rows). This is chosen behaviour, not
recovered 1.50 behaviour. Both traces are recovered: the intensity trace (the shipped default) and
the colour trace (`enableIntensityLightmaps 0`), which writes RGB lightmaps from what each light's
views see over the ambient colour. The colour trace has not yet been compared with a retail-editor
golden.

An object is traced from its mesh's precomputed sample grid: `<template path>/Meshes/<template
name>.samples` for geom 0, lod 0, otherwise `.samp_<geom><lod>` (the SMP1 and SMP2 layouts and an
older one without a magic word). No stock archive ships these files; the art exporters write them.
A template with `lightmapOverride` caps the grid at its `setLightmapSizeAll` size. The sampler writes
the object's lightmap, dilated and converted to DXT1 (DXT5 when `lightmapFormat` is not 1) with mips,
as `<Editor_LevelSavePath>/<GSLevelDirectory><GSLoadLevel>/Lightmaps/Objects/<template>` plus the
position suffix the game's loader expects. Outside the renderer's editor mode the game reads object
lightmaps only from the level's atlas (`Lightmaps/Objects/LightmapAtlas.tai`). The 1.50 rows `StaticMeshRenderer.loadAllLightMapFilesDLL
<directory> <extension>` (one atlas, named `LightmapAtlas`) and `StaticMeshRenderer.loadAllLightMapFiles
<directory> <extension>` (numbered batches `LightmapAtlas0`, `LightmapAtlas1`, ...) pack a directory's
lightmaps through TextureAtlasBuilder.dll, reading and writing under `Editor_LevelSavePath`; the
directory is the level's object-lightmap directory relative to that root
(`<GSLevelDirectory><GSLoadLevel>/Lightmaps/Objects/`) and the extension `.dds`. Both
bind in the native and editor flavours, as do `GeometryTemplate.setLightmapSizeAll` and
`Object.geometry.GenerateLightmapForThisInstance`; the retail-compatible flavour publishes no console
rows. The editor mounts `bf2editor/LightmapSamples*.zip` at `Objects` when the object archives are
mounted, as the retail editor's setup did. Its object trace starts from the level's own object
lightmaps - the level's atlas cut back into single lightmaps (`Framework/LightmapAtlas`), then the
single lightmaps the editor kept in `Editor/Lightmaps/Objects` - so the re-packed atlas keeps every
object the trace does not reach; stock levels ship only their atlas. The re-packed atlas goes into
`Lightmaps/Objects` and the traced single lightmaps into `Editor/Lightmaps/Objects`.
The game's 1.50 `StaticMesh.fx` comments out its include of the lightmap-generation techniques the
trace draws static meshes with as occluders; the editor's flavour compiles it with that include
(`RendDX9/Effect.cpp`), as the retail editor's own shader did, so terrain lightmaps carry the
objects' shadows. This is chosen behaviour for the editor; the game images are unchanged.

Editable roads are shared renderer code recovered from the 1.50 RendDX9 image (`Geom/RoadEditable.cpp`,
`Geom/RoadTemplate.cpp`, `Geom/RoadEditableRenderer.cpp`, `GeomMisc/EditorSpline.cpp`,
`GeomMisc/PerlinNoise.cpp`); 1.50 binds no console rows for them. Their interfaces are declared in
headers the renderer and the editor both include (`Geom/IRoadEditable.h`, `Geom/IRoadTemplate.h`,
`Geom/IRoadEditableRenderer.h`, `GeomMisc/IEditorSpline.h`, `GeomMisc/IPerlinNoise.h`), whose strings
are the renderer's host string in its image and `std::string` in the editor's. The editor's road
module (`App/RoadNetwork`) makes the objects through the class manager, keeps them alive (a road holds
no reference to its spline, template or noise) and implements the retail editor's road rows over them.
In the editor's renderer flavour `RoadEditable` takes its buffers out of the buffer manager when it
drops them: the shipped body releases a dropped vertex buffer a second time on its next rebuild, which
the retail Memory.dll heap absorbed. This is chosen behaviour for the editor; the game images keep the
shipped body.

The bots' navigation mesh in the editor (`App/LevelNavmesh`, [navmesh](navmesh.md)) is the game's own code. The editor
does not load the AI library, so the files that make, correct, check, open and read back a mesh (`AI/AIDLL/AI/Navmesh`,
without `NavmeshSystem`, `NavmeshPilot` and `NavmeshView`) are compiled into it from the same sources. What both sides
do with a level - its settings, the changes by hand, which squares to make again, the report - is in `NavmeshModel`;
`NavmeshSystem` is the game's side of it, `App/LevelNavmesh` the editor's. The world is read by the executable's
`BFNavmeshWorld` in both. The editor takes the collision objects of the overgrowth out of a level it opens; they are put
back while the world is read (`EditorLevel::withPlants`), or the bots would walk through trees there.

The editor's `App/` layer owns the window, engine host, editing session, and renderer
integration. `Framework/` supplies command history, selection, settings, file readers and
writers, and source-control interfaces. Editing tools live with the application. Its framework
checks run without starting the engine, while viewport and content tests need a game
installation and the rebuilt editor renderer.

The editor uses Dear ImGui and ImGuizmo for its interface. Its renderer and texture atlas
DLLs are built separately from the client's plugin outputs. The source-control interface
registers `NullSourceControl` by default; editing does not require Perforce. Console
bindings expose editing operations through the same session used by the UI; see the
[editor console](editor-console.md) for commands and replay behavior.

Retail-compatible files and `.con` semantics are the editor's compatibility boundary.
Compare output with retail-editor golden files. An unfinished operation reports its failure;
it must not claim to have saved or compiled content. Follow the [editor build steps](building.md#editor)
for its dependencies, checks, and output directories.


Every editor save is planned before anything is written (`Framework/SavePlan`): each part of the
level - its object and settings files, the gameplay layers, templates, materials, animation systems,
descriptions, painted maps, compiled terrain, overgrowth, roads, lightmaps - adds the files it would
write and the step that marks it saved, without writing. The plan can be shown first (File > Save,
`EditorLevel.preview`, with a line diff of each text file). Writing it puts each new file beside its
target, copies every file it replaces into the level's backup folder
(`bf2editor/Backups/<mod>/<level>/<date and time>/`, with a manifest), and only then replaces the
targets; if one cannot be replaced, the ones already replaced are put back, so a save never leaves the
level half written. A part that cannot be saved (a file from a mounted archive, one source control
refuses) is reported and left unsaved; the other parts are written. A backup can be put back with
every save after it (`EditorLevel.restore`), which is itself a backed-up save. The retail editor wrote
each file as it went and kept no backup; this is chosen behaviour for the editor.

The HUD editor is an addition; the retail editor left HUD scripts to a separate tool. Unless started with
`+hud 0`, the editor runs the client's own HUD start-up: the HUD's modules, the `HudManager` singleton the renderer
takes its paint hook from, and `BF2HudManager::init`. The renderer then updates and paints the HUD
itself. `App/HudEditor` decides whether the HUD is drawn through the renderer's retail
`renderer.drawHud` row: in soldier mode, or while the panel previews it. A preview holds the
selected part's show variables and runs the HUD's widget update, which the game runs only for a player
in a vehicle. `Framework/HudSetup` keeps the scripts `HudSetupMain.con` runs as lossless lines and
tracks hudBuilder's selection across them, so every row belongs to its node. An edit is a line edit
through the undo history. A row the builder can safely take again is replayed on the live HUD; a
failing builder row ends the process, so the editor checks the live object and the row's words first.
`Bf2TransformNode` reports where each node is updated, so the view's outline follows the game's own
layout; that hook is compiled only into the editor's copy of the file. The save rewrites the menu
archives that hold the scripts (`Framework/ArchiveRewrite`). The engine keeps its archives open, so a
save part may unmount them just before the save plan replaces its targets and mount them again
afterwards.

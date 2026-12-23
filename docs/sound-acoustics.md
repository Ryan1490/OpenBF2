# Cover, outdoor reflections and ambient zones

[CHOSEN, not recovered] [Ryan1490/OpenBF2 issue 16](https://github.com/Ryan1490/OpenBF2/issues/16)
continues the optional audio work from [issue 15](https://github.com/Ryan1490/OpenBF2/issues/15).
Use a matched client and BF2Audio build. Existing mods need no files or commands.
The public virtual interfaces, network protocol, demos, damage, AI and dedicated
simulation are unchanged. Stereo remains the default. HRTF remains opt-in.

## Controls

Use `sound.setProperty "acoustic-cover" 0` to turn off obstacle weighting.
The three switches default to 1 and follow the existing `sound-rework` master.

| Property | Behavior when enabled |
| --- | --- |
| `acoustic-cover` | Measure partial openings, update after moving and scale mix ducking and blast shock by exposure. |
| `room-response` | Sample nearby facades and blend the map's EAX return. |
| `stable-zones` | Index static ambience, limit boundary switching and discard superseded fade requests. |

The template's existing global effect level still scales obstruction. A value of
zero also opts that source out of protection from shock. Dry sounds stay dry.
The map's EAX preset and the template's send remain authoritative. There is no
new echo voice, audio resource, mixer thread or mandatory setting.

## First arrival

The client measures along the existing segment to a distant source or up to
three near segments at 40 m or less. The source and first-person vehicle are
excluded. The first segment may also test the heightmap. A ridge acts as full
cover. After finding an opening, further segments can refine the fraction of
blocked paths. The optional lateral probe, heightmap test and segments after
the first opening share four extra queries per positive sound update. With
no budget left, use only the ordinary obstruction paths. Per-frame placement
does not replenish the budget.

The configured maximum times the squared fraction of tested paths blocked
gives the geometric obstruction. An existing listener or mod filter remains
in effect. EAX attenuates high frequencies and retains more direct gain.
Without EAX the existing software gain factor applies. Each update can change
obstruction by 0.1 after the initial answer. Finite sounds take their mix
exposure at arrival. Loops follow the smoothed value. Only a successful first
voice start can cause shock, including after a propagation delay. A resumed
voice cannot fire a second shock. With cover c, the shock multiplier is
1 - 0.90c and the ducking multiplier is 1 - 0.72c.

Sound user word 1 retains the last clear ray in two bits, plus a ticket
and a quantized geometric value before atmospheric attenuation. Word 2
still carries the total and its countdown. A 32 KiB ring records up to
1,024 measured pairs of endpoints and their listener view generation.
Overwritten entries miss. Reuse compares displacement since measurement,
independent of grid boundaries. Listener tolerance grows from 2 to 6 m by
200 m, emitter tolerance from 2 to 48 m by 400 m. A changed view rejects
all previous paths. A separate table of 512 exact-key entries
shares one update's answers. Hash collisions cause fresh queries. Fresh voices
remain eligible immediately. The existing limit of 24 renewals applies even
after a camera cut. Deferred invalid answers contribute no cover. A moving or
destroyed wall under a stationary path is detected on refresh.

Static destruction, repair and window changes mark a single bounding box on
the client. Before the next audio update, matching path bounds are invalidated
in the fixed history and nearby facade samples expire. Unknown bounds expire
the whole cache. Reuse never bypasses the existing 24-renewal limit or the
four extra queries. There is no scene walk or additional network field.

## Source pressure

The existing explosion bass layer uses a separate OpenAL handle. At most
eight may run, only when the device can still provide the full direct pool
and a spare. Active and queued direct requests count first. A full mix
drops the layer and keeps the original explosion. With 196 sources and a
pooled reserve of four, the direct limit is 192. Without pooling it is 196.

With the rework enabled, each candidate must fail to obtain a voice before
it can displace an existing sound. Check expiry and per-file limits first.
One failed retry ends displacement for the update. A refused start keeps
its scheduled frame for lateness and tie breaking. The existing priority
threshold, 15 percent margin, and maximum voice setting are unchanged.

## Environment

One of eight horizontal sectors is sampled up to 24 m away on each eligible
EAX tick. Opposing surfaces give a stronger return. The facade component
reaches at most 0.22 and respects the client's reverb ceiling. Listener jumps
over 6 m and changed vehicle roots discard previous sectors. The existing
vertical probe remains the indoor indicator. The DLL smooths the stronger of
that result and the facade return. No reflections are synthesized for maps
without a usable preset. This version does not simulate material transmission,
source-side reflections, directional echoes or wave propagation.

Two experimental properties default to zero. Set either to 1 to audition it
with EAX. Both ignore first-person sounds, voice, interface and ambience.

* `edge-response` restores at most 20% of the geometric broadband loss when
  some rays pass and others hit. The EAX treble filter stays in place. This
  approximates an opening without changing exposure or tracing a new path.
* `facade-direction` uses opposite sectors after a complete sweep. Outdoor
  reflections lose up to 3 dB of treble across the weaker axis. This is a
  change of timbre on the existing send and creates no separate echo.

Keep both off pending hardware, geometry and listening checks.

An independent experiment, `early-reflections`, defaults to 0. Set it before
loading a level to cache filtered 50 ms attacks (384,000 mono frames across
all files). Only short, static mono weapon or blast recordings without a loop,
cone or intro are candidates. Streams, first-person and dry sounds remain
unchanged. With outdoor EAX, mirror the actual emitter in each recent static
plane and retain the shortest valid path within six metres of the contact.
Discard opposite sides, grazing paths with negligible excess, missing normals
and stale probes. The silent lead equals the excess distance divided by
343 m/s, rounded in samples at playback pitch. This is a local planar
estimate, with no visibility guarantee beyond the sampled contact.

Two concurrent returns at most share the eight optional layer slots with bass.
Only one may start per update. Stop them on voice pressure, source loss or
shutdown. They never enter the sound scheduler or trigger a shock. Check
`stat-returns` to distinguish a lack of candidates from an inaudible return.

## Ambience

An explicit trigger retains priority. At file load, 32 through 65,536 static
zones can use a bounding volume tree. Each query respects the original reverse
scan rank, spherical distance and inclusive vertical limit. Editing a trigger
invalidates the tree until the next sort. Small sets, invalid bounds, edits
and larger sets use the ordinary scan. Interactive reordering stays live.

At a boundary keep the previous valid zone or silence until the listener is
at most 0.6 m inside the new sphere and 0.15 m inside its height limit. The
margin is capped at 5 percent of each dimension. Never extend the old zone.
A jump over 6 m selects immediately. Authored fades and stereo files are kept.
If the listener turns back during a built-in linear crossfade, stable zones
reverse the two ramps in place and drop obsolete requests. Their levels and
playheads continue without another voice. Silence, explicit triggers, live
editing and custom envelopes keep the queued transition.
Returning to the incoming zone cancels a stale queued request. Identical first
files continue without a restart. By default only the existing outgoing and
incoming voices participate.

An independent experiment, `zone-blend` (0 by default, full mix at 1),
requires stable zones. Blend the primary with one overlapping parent and
optionally the largest zone as a background when its radius reaches 256 m
and twice the primary radius, without an authored height limit. The second
search examines at most 96 tree nodes, or fewer than 32 entries without a
tree. An exhausted budget omits the second local voice. No new rays.

Only single-file, loaded infinite loops without custom volume envelopes
participate. Aliases share a recording. The weights follow edge depth and
indoor obstruction, interpolate with a common coefficient and sum to one
before applying authored levels. At most three loops play. The ordinary
two-way fade takes over for unrelated zones. Explicit triggers, editing and
voice pressure retire extra loops. Leave eight direct slots before starting
the blend and four to keep it. Both secondary loops count towards the same
eight optional voices as bass and early reflections. A request still waiting
after scheduling retires both extra loops. `stat-zone-layers` counts optional starts
requested by the mixer, not successful OpenAL allocations.

## Checks

Build and run `Code/Tests/SoundAcoustics/paths.cpp` and `zones.cpp` separately
with a C++14 compiler and assertions enabled. The latter compares 4,096
queries on an 8,192 m square to the reverse scan. In a client, the sound
statistics show active blast cover, exterior contribution, queries including
the extra subset, and reused answers. The corresponding properties are
`stat-cover`, `facade-return`, `stat-rays` and `stat-reuse`.

The shock meter retains distance in metres, initial strength and protection
from the explosion that raised the envelope until another attack wins or the
level decays to zero. A tie leaves the first attack in place. In x64 F10
captures, each increase emits a `shock_raise` event with `distance_m`,
`shock_peak` and `shock_cover`. Multiple increases in one update are possible.
The last increase determines the displayed values before decay. No additional
geometry query, path lookup or shared-memory layout change is required.

Before marking gameplay validated, compare an explosion at equal range in
clear sight, behind a wall, through a window and behind a ridge. Repeat
during a burst and after a wall is destroyed. Check open ground, a street,
a roof, two floors, repeated shoreline crossings, a vehicle and a teleport.
Repeat with EAX disabled, an unchanged mod, a large map and two clients
on a dedicated server. Capture both frame and sound-update percentiles.

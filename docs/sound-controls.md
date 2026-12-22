# Template mix and radio reports

[CHOSEN, not recovered] [Ryan1490/OpenBF2 issue 15](https://github.com/Ryan1490/OpenBF2/issues/15).
Use the matching client and audio module. No map changes, sound assets, server settings or packet fields are required.

## Sound templates

The following properties are optional on the active Sound template. Use them only in OpenBF2 scripts.
The dedicated registry accepts them without opening audio. An omitted property or `auto` inherits the automatic mix.
The last matching `sound.setProperty` rule for gain, range or category takes precedence over that template field.
Removing a rule reveals the template again. Configure templates before level classification.

| Property | Meaning |
| --- | --- |
| `ObjectTemplate.soundCategory` | One existing family from `SoundEngine/SoundCategory.h`, such as `heavy`, `heli` or `ambience` |
| `ObjectTemplate.soundRole` | Diagnostic role compatible with the final family. See `namedRole` in `SoundProfile.h` |
| `ObjectTemplate.soundGainScale` | 0 to 4, applied once with the family gain after the authored envelope |
| `ObjectTemplate.soundRangeScale` | 0.25 to 4, for spatial sources only |
| `ObjectTemplate.soundBass` | 0 to 1, seven levels of the existing separate 3D explosion layer, no change to file equalization |

The client keeps the original family in F10. In a capture, roles refine the evidence with the projectile, firing mode,
magazine, velocity and carrier. They do not retune a family by themselves. A shared claim stays broad. A template
adjustment applies to every instance of that template. Separate templates can reference the same recording.
The optional `BF2_SOUND_LOG` report lists the automatic family, role, sub multiplier and invalid property mask
(1 category, 2 role, 4 gain, 8 range, 16 bass). Invalid input leaves the last valid value in place.
The existing 8-bit gain/range format is unchanged. The high three bits carry sub level only to the audio module.
A zero code inherits the full layer. Disabling the shared bass treatment or using a file without a sub buffer
cannot be reversed by a template.

## Enemy reports

`openbf2.audio.spottedVolume` and `openbf2.audio.spottedRepeat` default to 100. Both use integer percentages,
in steps of five on the Sound page. They are saved locally with other OpenBF2 settings. The original game voice
control now applies to radio, its filter and proximity speech, which previously used the effects group. The mod's
own voice and radio gains still apply. The secondary percentage multiplies the first one.

At 100 and 0 the first call plays, then matching calls from that sender on that team and channel are silent
for three seconds from the first call. Other players, channels and message types remain audible. The event has
no reliable target identity. Two enemies of one type can therefore share a window. An unresolved sender does not
consume a window. A level owns 64 entries. A new listening team clears them. The lookup accepts `spotted`,
`*_spotted` and messages referenced by a radio template. Text, markers and gestures do not depend on the gain.
No report changes live voice chat. At 0 on the first slider no report is queued, including its filter.

## Checks

Build the standalone C++14 tests in `Code/Tests/SoundMix` with the client's build definitions.
`radio.cpp` and `profile.cpp` each stand alone. Link `playback.cpp` against `VoiceMessages.cpp` and
`NullSound.cpp` with function-level linking and unused function elimination. Build that test twice, with
`DEDICATED=0` and `DEDICATED=1`. Run `Code/Tests/graphics_settings.cmd` with the modern menu extension
for both languages, profile save, reset and preset independence. Qualify on a dedicated server with two clients
using different settings, a proximity call, a radio call, a team switch, reconnection and an unmodified large map.

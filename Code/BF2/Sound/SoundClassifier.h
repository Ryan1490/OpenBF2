// [CHOSEN, not recovered] Sound rework: which category each sound template belongs to, worked out
// from the object that plays it (docs/retail-fixes.md, "Sound rework").

#ifndef SOUND_SOUNDCLASSIFIER_H
#define SOUND_SOUNDCLASSIFIER_H

#include <string>

namespace dice {
namespace hfe {

// Goes over every loaded object template; runs before the sound files are loaded.
void classifySounds();

// Runs them again when a rule changed since, so Sound.con and scripts can be tried while playing.
void refreshSoundRules();

// sound.setProperty with a pattern - true when `name` was such a rule:
//   "<category>:<pattern>" 1    the category (0 drops the rule)
//   "gain:<pattern>" <factor>   the level of these sounds alone (1 drops the rule, 0 silences them)
//   "range:<pattern>" <factor>  the distance they carry
//   "layers:<pattern>" 0        all the recordings of these shots play together again (1 drops the rule)
// The pattern is looked for in the name of the sound template, of every object that carries it (the
// weapon, the vehicle) and in the file paths; `*` stands for anything. The last rule that matches wins.
bool setSoundRule(const std::string& name, float value);

} // namespace hfe
} // namespace dice

#endif // SOUND_SOUNDCLASSIFIER_H

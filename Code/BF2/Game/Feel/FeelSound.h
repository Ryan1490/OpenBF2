// [CHOSEN, not recovered] docs/stun.md. What rings in the ears of the player of this computer, and what he still hears of the rest.
#ifndef GAME_FEEL_FEELSOUND_H
#define GAME_FEEL_FEELSOUND_H

#include "FeelRules.h"

#include "../../Sound/ISoundEvaluator.h"

#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
class ISound;

namespace feel {

// The sounds of one state, one over the other: Sound templates of the mod, or the engine's own. A loop goes with the state; a recording that ends by itself is played once.
class Ring
{
public:
    explicit Ring(const char* own) : m_own(own) {}                    // the sound of the engine; 0: it has none
    void play(const Layers& layers, float strength, float share);       // each time; strength: 0 to 1, of the state; share: of the player
    void stop();

private:
    struct One
    {
        ISound*        sound = 0;
        ScaleEvaluator scale;
        float          level = 0.0f;
        bool           loops = true, begun = false, shaped = false;
    };
    void make(const Layers& layers);

    const char* const                  m_own;
    std::string                        m_key;
    std::vector<std::unique_ptr<One> > m_all;
};

// dull: 0 to 1, how much of the other sounds is lost; speed: 1 as ever; gone: 0 to 1, silence; shut: 0 to 1, how much of their highs is gone;
// away: 0 to 1, how weak they are.
void hears(float dull, float speed, float gone, float shut, float away);

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_FEELSOUND_H

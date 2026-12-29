// [CHOSEN, not recovered] docs/bot-brain.md, "At arm's length": the rules that need no engine.
#undef NDEBUG
#include <cassert>
#include <cstdio>

#include "../BF2/AI/AIDLL/AI/Brain/CloseRules.h"

using namespace dice::hfe::ai::brain;

// Seconds until he is on a man `away` metres off, who starts `from` radians beside his nose and runs round him at `speed`; the game turns him by `rate` of what
// he asks for. `kept`: the share of the next three seconds that he stays on him.
static float onto(float accuracy, float away, float from, float speed, float rate, float& kept)
{
    const float step = 1.0f / 30.0f, moves = speed / away * step;
    const CloseHand hand = closeHandAt(accuracy);
    CloseTurn turn;
    turn.begin(0.2f);
    float off = from, first = -1.0f;
    int on = 0, all = 0;
    for (int i = 0; i < 300; ++i)
    {
        off += moves - turn.asks(off, moves, hand.turns * step) * rate;
        const bool sits = std::fabs(off) < closeWithin(away);
        if (sits && first < 0.0f)
            first = i * step;
        if (first >= 0.0f && all < 90)
        {
            ++all;
            on += sits ? 1 : 0;
        }
    }
    kept = all ? static_cast<float>(on) / all : 0.0f;
    return first;
}

int main()
{
    // The better he is the faster he comes round, and nobody needs a second and a half for it.
    float kept = 0.0f;
    const float worst = onto(0.2f, 4.0f, 1.57f, 0.0f, 0.2f, kept), best = onto(1.0f, 4.0f, 1.57f, 0.0f, 0.2f, kept);
    assert(worst > best && best > 0.05f && best < 0.35f && worst < 1.0f);
    // Whoever runs round him at four metres is followed, whatever part of it the game turns him by.
    for (float rate = 0.05f; rate < 0.45f; rate += 0.1f)
    {
        assert(onto(1.0f, 4.0f, 1.57f, 5.5f, rate, kept) < 0.8f && kept > 0.9f);
        assert(onto(0.8f, 4.0f, 3.1f, 5.5f, rate, kept) < 1.5f && kept > 0.85f);
    }
    // A chest: a quarter of a metre to each side, near or far; never the whole world, and never a needle.
    assert(closeWithin(4.0f) > 0.05f && closeWithin(4.0f) < 0.08f && closeWithin(0.5f) <= 0.3f && closeWithin(100.0f) >= 0.02f);

    // At arm's length he shoots it out, whatever comes in. Not blinded, not for a tank, and not with a launcher.
    CloseFacts man;
    man.away = 5.0f;
    man.armed = true;
    assert(shootsItOut(man, 14.0f));
    man.away = 15.0f;
    assert(!shootsItOut(man, 14.0f) && !shootsItOut(man, 0.0f));
    man.away = 5.0f;
    man.armed = false;
    assert(!shootsItOut(man, 14.0f));
    man.armed = true;
    man.blind = true;
    assert(!shootsItOut(man, 14.0f));
    std::puts("bot close: ok");
    return 0;
}

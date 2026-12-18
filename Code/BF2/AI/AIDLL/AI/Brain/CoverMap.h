#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: tactical points, the places a soldier may go to for a reason.
//
// Candidates are found by walking straight on the navigation mesh from a few anchors: where such a walk is
// stopped, something stands. The most promising ones are then looked at from where the threats are.

#include <vector>

#include "BrainWorld.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct CoverQuery
{
    unsigned int bot = kNobody;
    int side = 0;
    Information* own = 0;
    Purpose purpose = PurposeRefuge;
    std::vector<Vec3> anchors;              // places to look around
    float radius = 12.0f;                   // around each
    const std::vector<Vec3>* route = 0;     // PurposeBound: the way to go
    float from = 0.0f, wanted = 0.0f;       // metres along it: where he is, how many more he wants
    bool bounded = false;                   // the place has to be within `within` metres of `centre`
    Vec3 centre = {0.0f, 0.0f, 0.0f};
    float within = 0.0f;
    Vec3 watch = {0.0f, 0.0f, 0.0f};        // without a threat: where one might come from
    const std::vector<Contact>* threats = 0;
};

struct Place
{
    Vec3 at = {0.0f, 0.0f, 0.0f};
    Spot spot;
    float score = 0.0f;
};

struct CoverStats { int searches, candidates, rays, found; };
CoverStats& coverStats();

// Whether the searches of this frame are used up.
bool coverBusy();
// The best place, taken for this bot until it asks again or frees it. False: none is worth it.
bool findCover(const CoverQuery& query, float worst, Place& out);
void freeCover(unsigned int bot);

// How a soldier at `at` is hidden from these threats.
struct Hidden { bool standing, crouched, prone; };
Hidden hiddenAt(const Vec3& at, IAIObject* own, const std::vector<Contact>& threats);

void forgetCover();                         // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice

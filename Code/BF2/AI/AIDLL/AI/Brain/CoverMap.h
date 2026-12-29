#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: tactical points, the places a soldier may go to for a reason.
//
// Candidates are where straight walks on the navigation mesh from a few anchors end (something stands there) and a
// loose grid around each. The most promising ones are then looked at from where the threats are.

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
    Vec2 going = {0.0f, 0.0f};              // m/s: what lies behind a running man costs him more
    std::vector<Vec3> anchors;              // places to look around
    std::vector<Vec3> refused;              // and places he found no way to
    float radius = 12.0f;                   // around each
    const std::vector<Vec3>* route = 0;     // PurposeBound: the way to go
    float from = 0.0f, wanted = 0.0f;       // metres along it: where he is, how many more he wants
    bool bounded = false;                   // the place has to be within `within` metres of `centre`
    bool inSpace = false;                   // up and down count too: the zone of a flag is a sphere
    Vec3 centre = {0.0f, 0.0f, 0.0f};
    float within = 0.0f;
    Vec3 watch = {0.0f, 0.0f, 0.0f};        // without a threat: where one might come from
    const std::vector<Contact>* threats = 0;
    float best = 0.0f;                      // metres from which his weapon is at its best, 0 = any
    Vec2 gun = {0.0f, 0.0f};                // PurposeAmbush: where the gun of the tank, the first threat, points
    float reach = 0.0f;                     // and how far his launcher goes
};

struct Place
{
    Vec3 at = {0.0f, 0.0f, 0.0f};
    Spot spot;
    float score = 0.0f;
};

struct CoverStats { int searches, candidates, rays, found; double microseconds; };
CoverStats& coverStats();

// Whether the searches of this frame are used up.
bool coverBusy();
// The best place, taken for this bot until it asks again or frees it. False: none is worth it, and `out` is the least
// bad one if its score is not 0.
bool findCover(const CoverQuery& query, float worst, Place& out);
void freeCover(unsigned int bot);
// Along what hides him from the first of these, from `place` to the last spot that still does: there he can look past its end.
// False when it has none within a few metres, or when he sees over it as it is; `place` then stays.
bool coverEdge(const CoverQuery& query, const std::vector<Contact>& threats, Vec3& place);

// How a soldier at `at` is hidden from these threats.
struct Hidden { bool standing, crouched, prone; float cover; };       // cover: see coverFrom
Hidden hiddenAt(const Vec3& at, IAIObject* own, const std::vector<Contact>& threats);

void forgetCover();                         // a new map

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice

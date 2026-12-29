#pragma once
// [CHOSEN, not recovered] docs/navmesh.md: INavigator over the navigation mesh, for soldiers.
//
// What joins two places on foot is a floor, what joins them with ladders a zone. He looks for cover on his own floor; his
// squad's way may lead over any.

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

class MeshNavigator : public INavigator
{
public:
    static bool serves();                   // there is a mesh, and soldiers go by it
    // Whether nothing that stays where it is stands between two places near each other, as far as the mesh knows.
    static bool isOpen(const Vec3& from, const Vec3& to);
    // How many metres of it he has from there that way, `most` at the most.
    static float room(const Vec3& from, const Vec2& way, float most);
    // The nearest place around `at`, no more than so many metres over or under it, to which one gets from there on foot or by a ladder.
    static bool onLevel(const Vec3& from, Vec3& at, float around, float up, float down);
    // The nearest floor there, whether anything leads to it or not; `walks`: one gets there from `from`, on foot or up a ladder.
    static bool floorAt(const Vec3& from, Vec3& at, float around, float up, float down, bool& walks);
    // Places beside the corners of walls around there, on that floor.
    static void corners(const Vec3& at, float reach, std::vector<Vec3>& out);
    virtual bool route(int who, const Vec3& from, const Vec3& to, std::vector<Vec3>& way, bool& failed);
    virtual bool straight(const Vec3& from, const Vec3& to, Vec3& end);
    virtual bool stands(const Vec3& at);
    virtual bool reaches(const Vec3& from, const Vec3& to);
    virtual bool settle(const Vec3& from, Vec3& at);
    virtual float ground(float x, float z, float near);
};

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice

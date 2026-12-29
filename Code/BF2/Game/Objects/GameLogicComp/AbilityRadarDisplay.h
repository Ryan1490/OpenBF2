// [CHOSEN, not recovered] Ryan1490/OpenBF2#14. Local presentation of authorized samples.
#pragma once
#include "AbilityRadar.h"
#include "AbilityRadarPolicy.h"

namespace dice { namespace hfe { namespace world { namespace radar {
struct Panel
{
    Point origin;
    float yaw, range, phase, progress, angle, aperture, period, elapsed;
    Mode mode;
    bool active, starting, root, occupied;
    std::string id;
    const Art* art;
    bool damaged = false;
    const Policy* options = nullptr;
};
struct Mark
{
    Point pos;
    unsigned key;
    Kind kind;
    int slot; // -1 is shared. No antenna data for external sensors.
    double measured, acquired, expires;
    unsigned tone;
    // Derived only from consecutive authorized samples of this channel.
    Point velocity = {};
    bool movingSample = false;
    float heading = noHeading; // radians from north, clockwise: radarDirection
    bool facing = false;       // that is where he looks, and not where he goes
    bool echo = false;         // an antenna has him, and not only a mission
    bool mission = false;      // on the server alone: one has him, and he is told of more often
    int tells() const { return heading == noHeading ? 0 : facing ? 2 : 1; }
};
struct Display
{
    std::vector<Panel> panels;
    std::vector<Mark> marks;
    std::vector<Mark> merged;
    double now = 0;
    int select(const std::string& id) const
    {
        int found = -1;
        for (std::size_t i = 0; i < panels.size(); ++i)
        {
            const Panel& p = panels[i];
            if (!p.art) continue;
            if (id == "auto" && p.occupied) return int(i);
            if ((id == "root" || id == "auto") ? p.root : p.id == id)
            {
                if (found != -1) return -1;
                found = int(i);
            }
        }
        return found;
    }
    // [CHOSEN, not recovered] #20. Select only inside the caller's authorized subset.
    static const Mark* closest(const std::vector<Mark>& candidates, const Point& origin)
    {
        const Mark* best = nullptr;
        float limit = 0.f;
        for (const Mark& mark : candidates)
        {
            const float dx = mark.pos.x-origin.x, dz = mark.pos.z-origin.z;
            const float d = dx*dx+dz*dz;
            if (!best || d < limit || (d == limit && mark.key < best->key))
            { best = &mark; limit = d; }
        }
        return best;
    }
    // The later one says where he is. Where he looks counts more than where he goes, and that more than nothing, whoever has measured him last.
    static void merge(std::vector<Mark>& out, const Mark& mark)
    {
        for (Mark& old : out)
            if (old.key == mark.key)
            {
                const Mark was = old;
                const bool later = was.measured < mark.measured;
                const Mark& points = mark.tells() > was.tells() || (mark.tells() == was.tells() && later) ? mark : was;
                if (later) old = mark;
                old.heading = points.heading;
                old.facing = points.facing;
                old.echo = was.echo || mark.echo;
                return;
            }
        out.push_back(mark);
    }
    void subset(int slot, bool all, const std::string& contacts, std::vector<Mark>& out) const
    {
        out.clear();
        if (!all && slot < 0) return;
        for (const Mark& mark : marks)
        {
            if (mark.slot < 0 ? contacts == "own" : (contacts == "shared" || (!all && slot != mark.slot))) continue;
            merge(out, mark);
        }
    }
};
const Display& display();
std::string takeTone(bool (*ready)(const std::string&) = nullptr);
void serverClock(unsigned tick);
void updateLoops();
}}}}

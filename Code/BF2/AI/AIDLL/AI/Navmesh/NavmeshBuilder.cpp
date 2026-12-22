// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshBuilder.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <new>
#include <vector>

#include "../../../../External/recastnavigation/Detour/Include/DetourAlloc.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourNavMesh.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshBuilder.h"
#include "../../../../External/recastnavigation/Recast/Include/Recast.h"
#include "NavmeshScene.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const int kSquare = 128;                // cells a side
const int kOutside = 32;                // added to the area of a cell outside the combat area, until the polygons are made
const int kDear = 8, kDearer = 16;      // the same for what costs two or four times as much there
const int kAreas = 7;                   // what is left of it then: a NavmeshArea
const int kSill = 63;                   // the area of a cell that crossSills() has opened, until cutSills() is done
const int kSlick = 61;                  // of a floor whose edges give his feet no hold, until cutSlickKerbs() is done
const int kAslant = 62;                 // of one that is not level either: it holds him, and carries him aside all the same
const float kLevel = 0.97f;             // how far the normal of a level one rises at least: 14 degrees
const float kSlickKerb = 0.1f;          // metres he gets up such an edge all the same (measured: 0.12 at once, 0.16 hardly)
const float kBrink = 0.5f, kDrop = 0.9f;        // metres he keeps from a drop, and what makes one: so far down a metre on
const float kBank = 2.0f, kSteep = 0.65f;       // or ground that far down for each metre, and for two: he would slide to its foot
const int kMaxCells = 65535;

struct Deleter
{
    void operator()(rcHeightfield* p) const { rcFreeHeightField(p); }
    void operator()(rcCompactHeightfield* p) const { rcFreeCompactHeightfield(p); }
    void operator()(rcContourSet* p) const { rcFreeContourSet(p); }
    void operator()(rcPolyMesh* p) const { rcFreePolyMesh(p); }
    void operator()(rcPolyMeshDetail* p) const { rcFreePolyMeshDetail(p); }
};

typedef std::unique_ptr<rcHeightfield, Deleter> Field;
typedef std::unique_ptr<rcCompactHeightfield, Deleter> Open;
typedef std::unique_ptr<rcContourSet, Deleter> Contours;
typedef std::unique_ptr<rcPolyMesh, Deleter> Polygons;
typedef std::unique_ptr<rcPolyMeshDetail, Deleter> Detail;

// Keeps the last thing Recast complained of.
class Context : public rcContext
{
public:
    Context() : rcContext(true) { enableTimer(false); }
    std::string error;

protected:
    virtual void doLog(const rcLogCategory category, const char* text, const int)
    {
        if (category != RC_LOG_PROGRESS)
            error = text;
    }
};

// What he steps up, in cells. Heights are rounded up to one, so that a rise may be almost one more in metres than in cells: for a
// soldier, whom a kerb two centimetres too high holds for good, that one is left out.
int stepOf(const NavmeshSettings& settings, int layer, float cell)
{
    return layer == LayerSoldier ? std::max(1, static_cast<int>(settings.SoldierStep / cell + 0.01f) - 1)
                                 : static_cast<int>(settings.VehicleStep / cell + 0.01f);
}

int cellsIn(float metres, float cell)
{
    return static_cast<int>(std::ceil(metres / cell - 0.001f));
}

unsigned char bodiesOf(int layer)
{
    return layer == LayerSoldier ? 1 << BodySoldier : layer == LayerBoat ? 1 << BodyBoat : kAllVehicles;
}

// What was changed by hand within one square, for some bodies.
class ByHand
{
public:
    struct Word
    {
        bool closed, opened;
        float times;                    // what a metre costs
    };

    ByHand(const NavmeshAdditions* additions, const float* low, const float* high, unsigned char bodies) : m_opens(false), m_parts(false)
    {
        const NavmeshEdits* const edits = additions ? additions->edits.get() : 0;
        for (std::size_t i = edits ? edits->dabs.size() : 0; i-- > 0;)
        {
            const NavmeshDab& one = edits->dabs[i];
            if (!(one.bodies & bodies) || one.at.x + one.radius < low[0] || one.at.x - one.radius > high[0]
                || one.at.z + one.radius < low[2] || one.at.z - one.radius > high[2])
                continue;
            m_dabs.push_back(&one);
            m_opens = m_opens || one.kind == NavmeshDab::Open;
            m_parts = m_parts || (one.kind != NavmeshDab::Avoid && (one.bodies & bodies) != bodies);
        }
        for (std::size_t i = 0; edits && i < edits->planks.size(); ++i)
        {
            const NavmeshPlank& one = edits->planks[i];
            const float wide = one.width * 0.5f;
            if (!(one.bodies & bodies) || std::max(one.from.x, one.to.x) + wide < low[0] || std::min(one.from.x, one.to.x) - wide > high[0]
                || std::max(one.from.z, one.to.z) + wide < low[2] || std::min(one.from.z, one.to.z) - wide > high[2])
                continue;
            m_planks.push_back(&one);
            m_parts = m_parts || (one.bodies & bodies) != bodies;
        }
    }
    bool hasDabs() const { return !m_dabs.empty(); }
    bool keeps() const { return m_opens || !m_planks.empty(); }         // some of it whatever stands beside it
    bool parts() const { return keeps() && m_parts; }                   // and not the same of it for each of those bodies

    // The later ones count, and come first here.
    Word on(float x, float y, float z) const
    {
        Word word = {false, false, 1.0f};
        bool judged = false, priced = false;
        for (std::size_t i = 0; i < m_dabs.size() && !(judged && priced); ++i)
        {
            const NavmeshDab& one = *m_dabs[i];
            if (!one.covers(x, y, z))
                continue;
            if (one.kind == NavmeshDab::Avoid)
            {
                word.times = priced ? word.times : one.times;
                priced = true;
                continue;
            }
            if (!judged)
            {
                word.closed = one.kind == NavmeshDab::Close;
                word.opened = !word.closed;
                if (word.closed)
                    break;
            }
            judged = true;
            priced = priced || one.kind == NavmeshDab::Open;
        }
        return word;
    }
    // `beyond`: also that far past its ends.
    bool onPlank(float x, float y, float z, float beyond = 0.0f) const
    {
        for (std::size_t i = 0; i < m_planks.size(); ++i)
        {
            const NavmeshPlank& one = *m_planks[i];
            const float alongX = one.to.x - one.from.x, alongZ = one.to.z - one.from.z, offX = x - one.from.x, offZ = z - one.from.z;
            const float length = std::sqrt(alongX * alongX + alongZ * alongZ);
            const float far = (offX * alongX + offZ * alongZ) / length, aside = (offX * alongZ - offZ * alongX) / length;
            const float share = std::max(0.0f, std::min(1.0f, far / length));
            if (far >= -beyond && far <= length + beyond && std::fabs(aside) <= one.width * 0.5f
                && std::fabs(one.from.y + (one.to.y - one.from.y) * share - y) < 0.5f)
                return true;
        }
        return false;
    }

private:
    std::vector<const NavmeshDab*> m_dabs;
    std::vector<const NavmeshPlank*> m_planks;
    bool m_opens, m_parts;
};

// The corners of a floor laid by hand. False when it lies beside that square.
bool reaches(const NavmeshPlank& plank, const float* low, const float* high, Vec3 (&p)[4])
{
    plank.corners(p);
    return std::max(std::max(p[0].x, p[1].x), std::max(p[2].x, p[3].x)) >= low[0]
        && std::min(std::min(p[0].x, p[1].x), std::min(p[2].x, p[3].x)) <= high[0]
        && std::max(std::max(p[0].z, p[1].z), std::max(p[2].z, p[3].z)) >= low[2]
        && std::min(std::min(p[0].z, p[1].z), std::min(p[2].z, p[3].z)) <= high[2];
}

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

// What keeps his soles on a slope whose normal rises by `up`, as SoldierResponsePhysics::addFriction reckons it.
float gripOn(float friction, float up)
{
    const float up2 = up * up;
    return friction * up2 * up2 * up / std::max(std::sqrt(std::max(0.0f, 1.0f - up2)), 0.001f);
}

// What holds nobody but rises no more than a step above a floor that does: he is over it before he slides off. Doors of
// ships have such sills, with bevelled sides of bare steel. `most`: how many cells from that floor. `sills`: the nearest one.
void crossSills(rcHeightfield& field, int height, int step, int most, NavmeshSills& sills)
{
    static const int kX[4] = {-1, 0, 1, 0}, kZ[4] = {0, 1, 0, -1};
    struct Place
    {
        int x, z;
        rcSpan* span;
        NavmeshSill sill;
    };
    const int top = 0xFFFF;
    std::vector<Place> here, next;
    const auto reach = [&](const Place& from)
    {
        const int low = static_cast<int>(from.span->smax), roof = from.span->next ? static_cast<int>(from.span->next->smin) : top;
        for (int way = 0; way < 4; ++way)
        {
            const int x = from.x + kX[way], z = from.z + kZ[way];
            if (x < 0 || z < 0 || x >= field.width || z >= field.height)
                continue;
            NavmeshSill sill = from.sill;
            sill.away = (x - sill.x) * (x - sill.x) + (z - sill.z) * (z - sill.z);
            for (rcSpan* span = field.spans[x + z * field.width]; span; span = span->next)
            {
                const int ground = static_cast<int>(span->smax), sky = span->next ? static_cast<int>(span->next->smin) : top;
                if ((span->area != RC_NULL_AREA && span->area != kSill) || ground < sill.floor || ground > sill.floor + step
                    || std::min(roof, sky) - std::max(low, ground) < height)
                    continue;
                const std::pair<NavmeshSills::iterator, bool> known = sills.insert(std::make_pair(static_cast<const rcSpan*>(span), sill));
                if (!known.second && known.first->second.away <= sill.away)
                    continue;
                known.first->second = sill;
                span->area = kSill;
                const Place place = {x, z, span, sill};
                next.push_back(place);
            }
        }
    };
    for (int z = 0; z < field.height; ++z)
        for (int x = 0; x < field.width; ++x)
            for (rcSpan* span = field.spans[x + z * field.width]; span; span = span->next)
            {
                if (span->area == RC_NULL_AREA || span->area == kSill)
                    continue;
                const NavmeshSill sill = {static_cast<int>(span->smax), x, z, 0};
                rcSpan* const over = span->next;
                if (over && over->area == RC_NULL_AREA && static_cast<int>(over->smax) <= sill.floor + step)
                {
                    sills[over] = sill;                         // low over the floor itself
                    over->area = kSill;
                    const Place place = {x, z, over, sill};
                    next.push_back(place);
                }
                const Place own = {x, z, span, sill};
                if (most > 0)
                    reach(own);
            }
    for (int round = 1; round < most && !next.empty(); ++round)
    {
        here.swap(next);
        next.clear();
        for (std::size_t i = 0; i < here.size(); ++i)
            reach(here[i]);
    }
}

// Over a sill from one floor to another is one step in all, not one up to the sill and one more from there.
void cutSills(const rcHeightfield& field, const NavmeshSills& sills, int step, rcCompactHeightfield& open)
{
    std::vector<int> under(open.spanCount);             // the floor that carries him there; its own, if it holds him
    int count = 0;
    for (int i = 0; i < field.width * field.height; ++i)
        for (const rcSpan* span = field.spans[i]; span; span = span->next)
            if (span->area != RC_NULL_AREA)             // in the order of rcBuildCompactHeightfield()
            {
                const NavmeshSills::const_iterator sill = span->area == kSill ? sills.find(span) : sills.end();
                under[count++] = sill == sills.end() ? static_cast<int>(span->smax) : sill->second.floor;
            }
    for (int z = 0; z < open.height; ++z)
        for (int x = 0; x < open.width; ++x)
        {
            const rcCompactCell& column = open.cells[x + z * open.width];
            for (unsigned int i = column.index; i < column.index + column.count; ++i)
                for (int way = 0; way < 4; ++way)
                {
                    const int link = rcGetCon(open.spans[i], way);
                    if (link == RC_NOT_CONNECTED)
                        continue;
                    const unsigned int other =
                        open.cells[x + rcGetDirOffsetX(way) + (z + rcGetDirOffsetY(way)) * open.width].index + link;
                    if (std::max(open.spans[i].y, open.spans[other].y) <= std::min(under[i], under[other]) + step)
                        continue;
                    rcSetCon(open.spans[i], way, RC_NOT_CONNECTED);
                    rcSetCon(open.spans[other], (way + 2) & 3, RC_NOT_CONNECTED);
                }
        }
    for (int i = 0; i < open.spanCount; ++i)
        if (open.areas[i] == kSill)
            open.areas[i] = AreaStand;
}

// What lifts him over a kerb is the grip of his soles on its edge. Steel and ice have none. `unsure`: where they slip.
void cutSlickKerbs(rcCompactHeightfield& open, int most, std::vector<unsigned char>& unsure)
{
    for (int z = 0; z < open.height; ++z)
        for (int x = 0; x < open.width; ++x)
        {
            const rcCompactCell& column = open.cells[x + z * open.width];
            for (unsigned int i = column.index; i < column.index + column.count; ++i)
                for (int way = 0; way < 4; ++way)
                {
                    const int link = rcGetCon(open.spans[i], way);
                    if (link == RC_NOT_CONNECTED)
                        continue;
                    const unsigned int other =
                        open.cells[x + rcGetDirOffsetX(way) + (z + rcGetDirOffsetY(way)) * open.width].index + link;
                    if ((open.areas[other] != kSlick && open.areas[other] != kAslant)
                        || static_cast<int>(open.spans[other].y) - static_cast<int>(open.spans[i].y) <= most)
                        continue;
                    rcSetCon(open.spans[i], way, RC_NOT_CONNECTED);
                    rcSetCon(open.spans[other], (way + 2) & 3, RC_NOT_CONNECTED);
                }
        }
    for (int i = 0; i < open.spanCount; ++i)
    {
        if (open.areas[i] == kAslant)
            unsure[i] = 1;
        if (open.areas[i] == kSlick || open.areas[i] == kAslant)
            open.areas[i] = AreaStand;
    }
}

// Whether the ground goes away from under him that way: an edge, or a slope too steep to stand on. Not where a wall or a rail
// comes first.
bool falls(const rcHeightfield& field, int x, int z, int floor, int wayX, int wayZ, int step, int chest, float drop)
{
    const float length = field.cs * (wayX && wayZ ? 1.42f : 1.0f);
    const int most = cellsIn(1.0f, length);
    int lowest = floor, far = 0;                // beyond the border of the square he judges by the half metre he sees
    while (far < most)
    {
        const int nx = x + wayX * (far + 1), nz = z + wayZ * (far + 1);
        if (nx < 0 || nz < 0 || nx >= field.width || nz >= field.height)
            break;
        int ground = -0xFFFF;
        for (const rcSpan* span = field.spans[nx + nz * field.width]; span; span = span->next)
        {
            if (static_cast<int>(span->smax) <= lowest + step)
                ground = static_cast<int>(span->smax);
            else if (static_cast<int>(span->smin) < lowest + chest)
                return false;
        }
        lowest = std::min(lowest, ground);
        ++far;
    }
    return far * length >= 0.5f && (floor - lowest) * field.ch > drop * far * length;
}

struct Place
{
    unsigned int span;
    int x, z;
    std::size_t from;                   // where that began
};

// Marks what one walks to from these places within `wide` cells, and the places.
void warnAround(rcCompactHeightfield& open, std::vector<Place>& places, int wide)
{
    if (places.empty())
        return;
    std::vector<int> nearest(open.spanCount, wide * wide + 1);
    for (std::size_t i = 0; i < places.size(); ++i)
    {
        places[i].from = i;
        nearest[places[i].span] = 0;
    }
    for (std::size_t i = 0; i < places.size(); ++i)
    {
        const Place from = places[i];
        for (int way = 0; way < 4; ++way)
        {
            const int link = rcGetCon(open.spans[from.span], way);
            if (link == RC_NOT_CONNECTED)
                continue;
            const int x = from.x + rcGetDirOffsetX(way), z = from.z + rcGetDirOffsetY(way);
            const unsigned int span = open.cells[x + z * open.width].index + link;
            const int acrossX = x - places[from.from].x, acrossZ = z - places[from.from].z, away = acrossX * acrossX + acrossZ * acrossZ;
            if (away > wide * wide || away >= nearest[span])
                continue;
            nearest[span] = away;
            const Place place = {span, x, z, from.from};
            places.push_back(place);
        }
    }
    for (std::size_t i = 0; i < places.size(); ++i)
        if (open.areas[places[i].span] == AreaStand)
            open.areas[places[i].span] = AreaBrink;
}

// A floor that ends in a drop he cannot step down is closed at its edge. Slopes were judged by their normals.
void closeEdges(rcHeightfield& field, int height, int step)
{
    static const int kX[4] = {-1, 0, 1, 0}, kZ[4] = {0, 1, 0, -1};
    const int top = 0xFFFF;
    for (int z = 0; z < field.height; ++z)
        for (int x = 0; x < field.width; ++x)
            for (rcSpan* span = field.spans[x + z * field.width]; span; span = span->next)
            {
                if (span->area == RC_NULL_AREA)
                    continue;
                const int floor = static_cast<int>(span->smax), roof = span->next ? static_cast<int>(span->next->smin) : top;
                for (int way = 0; way < 4 && span->area != RC_NULL_AREA; ++way)
                {
                    const int nx = x + kX[way], nz = z + kZ[way];
                    if (nx < 0 || nz < 0 || nx >= field.width || nz >= field.height)
                        continue;
                    const rcSpan* const first = field.spans[nx + nz * field.width];
                    int lowest = top;
                    if (std::min(roof, first ? static_cast<int>(first->smin) : top) - floor > height)
                        lowest = -step - 1;                     // nothing under it at all
                    for (const rcSpan* other = first; other; other = other->next)
                    {
                        const int ground = static_cast<int>(other->smax);
                        const int sky = other->next ? static_cast<int>(other->next->smin) : top;
                        if (std::min(roof, sky) - std::max(floor, ground) > height)
                            lowest = std::min(lowest, ground - floor);
                    }
                    if (lowest < -step)
                        span->area = RC_NULL_AREA;
                }
            }
}

} // namespace

struct NavmeshBuilder::Cells
{
    int border, side;               // the square and its border
    float cell, height;
    float low[3], high[3];
};

NavmeshBuilder::NavmeshBuilder(const NavmeshScene& scene, const NavmeshSettings& settings)
    : m_scene(scene), m_settings(settings)
{
    const float limit = gripOn(1.0f, 1.0f / std::sqrt(1.0f + settings.SoldierSlope * settings.SoldierSlope));
    for (std::size_t i = 0; i < scene.level.friction.size(); ++i)
    {
        // Material 7001 holds nobody, whatever its friction says. His soles count for the other half.
        const float friction = i == 7001 ? 0.0f : (scene.level.friction[i] + 1.0f) * 0.5f;
        m_slick.push_back(friction < 0.65f);
        float least = 0.5f, most = 1.0f;
        for (int round = 0; round < 24; ++round)
        {
            const float middle = (least + most) * 0.5f;
            (gripOn(friction, middle) < limit ? least : most) = middle;
        }
        m_holds.push_back(std::min(most, 0.99f));               // a level floor holds him, ice as well
    }
}

bool NavmeshBuilder::makes(int layer) const { return (m_settings.layers & bodiesOf(layer)) != 0; }

NavmeshLayer NavmeshBuilder::layerOf(int body)
{
    return body == BodySoldier ? LayerSoldier : body == BodyBoat ? LayerBoat : LayerVehicles;
}

float NavmeshBuilder::radiusOf(int body) const
{
    return body == BodySoldier ? m_settings.SoldierRadius : body == BodyJeep ? m_settings.JeepRadius
         : body == BodyArmour ? m_settings.ArmourRadius : body == BodyTank ? m_settings.TankRadius : m_settings.BoatRadius;
}

float NavmeshBuilder::heightOf(int body) const
{
    return body == BodySoldier ? m_settings.SoldierLying : body == BodyJeep ? m_settings.JeepHeight
         : body == BodyArmour ? m_settings.ArmourHeight : body == BodyTank ? m_settings.TankHeight : m_settings.BoatHeight;
}

float NavmeshBuilder::border(int layer) const
{
    const float cell = layer == LayerSoldier ? m_settings.SoldierCell : m_settings.VehicleCell;
    const float radius = layer == LayerSoldier ? m_settings.SoldierRadius : layer == LayerBoat ? m_settings.BoatRadius
        : std::max(m_settings.JeepRadius, std::max(m_settings.ArmourRadius, m_settings.TankRadius));
    return (cellsIn(radius, cell) + 3) * cell;
}

NavmeshGrid NavmeshBuilder::gridOf(int layer) const
{
    const NavmeshGround& ground = m_scene.level.ground;
    NavmeshGrid grid;
    grid.originX = ground.originX;
    grid.originZ = ground.originZ;
    grid.size = kSquare * (layer == LayerSoldier ? m_settings.SoldierCell : m_settings.VehicleCell);
    grid.across = std::max(0, static_cast<int>(std::ceil((ground.width - 1) * ground.step / grid.size)));
    grid.along = std::max(0, static_cast<int>(std::ceil((ground.depth - 1) * ground.step / grid.size)));
    return grid;
}

void NavmeshBuilder::addGround(rcContext& context, int layer, const Cells& cells, rcHeightfield& field) const
{
    const NavmeshGround& ground = m_scene.level.ground;
    const int side = cells.side, edge = side + 1;
    std::vector<float> heights(static_cast<std::size_t>(edge) * edge);
    for (int z = 0; z < edge; ++z)
        for (int x = 0; x < edge; ++x)
            heights[static_cast<std::size_t>(z) * edge + x] =
                m_scene.groundAt(cells.low[0] + x * cells.cell, cells.low[2] + z * cells.cell);
    const float vehicleHolds = 1.0f / std::sqrt(1.0f + m_settings.VehicleSlope * m_settings.VehicleSlope);
    const float highX = m_scene.highX(), highZ = m_scene.highZ();
    for (int z = 0; z < side; ++z)
        for (int x = 0; x < side; ++x)
        {
            const float atX = cells.low[0] + (x + 0.5f) * cells.cell, atZ = cells.low[2] + (z + 0.5f) * cells.cell;
            const float* const row = &heights[static_cast<std::size_t>(z) * edge + x];
            const float a = row[0], b = row[1], c = row[edge], d = row[edge + 1];
            const float overX = (b - a + d - c) * 0.5f / cells.cell, overZ = (c - a + d - b) * 0.5f / cells.cell;
            const float up = 1.0f / std::sqrt(1.0f + overX * overX + overZ * overZ);
            float top = std::max(std::max(a, b), std::max(c, d));
            const float depth = m_scene.waterAt(atX, atZ) - (a + b + c + d) * 0.25f;
            unsigned char area = AreaClosed;
            if (atX < ground.originX || atZ < ground.originZ || atX > highX || atZ > highZ)
                top = cells.high[1];                            // beyond the map: a wall
            else if (layer == LayerBoat)
            {
                if (depth >= m_settings.BoatDepth)
                {
                    top += depth;
                    area = AreaStand;
                }
            }
            else if (layer == LayerVehicles)
                area = up >= vehicleHolds && depth <= m_settings.VehicleDepth ? AreaStand : AreaClosed;
            else if (depth > m_settings.WadeDepth)
            {
                top = std::max(top, m_scene.waterAt(atX, atZ) - m_settings.WadeDepth);
                area = AreaSwim;
            }
            else
            {
                const int ix = std::min(ground.width - 2, static_cast<int>((atX - ground.originX) / ground.step));
                const int iz = std::min(ground.depth - 2, static_cast<int>((atZ - ground.originZ) / ground.step));
                const unsigned short material = ground.materials[static_cast<std::size_t>(iz) * (ground.width - 1) + ix];
                area = up >= m_holds[material] ? AreaStand : AreaClosed;
            }
            const int high = std::max(1, std::min(kMaxCells, cellsIn(top - cells.low[1], cells.height)));
            rcAddSpan(&context, field, x, z, 0, static_cast<unsigned short>(high), area, 1);
        }
}

void NavmeshBuilder::addSolids(rcContext& context, int layer, const NavmeshAdditions* additions, const Cells& cells,
                               rcHeightfield& field) const
{
    const NavmeshLevel& level = m_scene.level;
    const float vehicleHolds = 1.0f / std::sqrt(1.0f + m_settings.VehicleSlope * m_settings.VehicleSlope);
    std::vector<unsigned int> near;
    m_scene.solidsIn(cells.low[0], cells.low[2], cells.high[0], cells.high[2], near);
    const std::size_t own = near.size();
    const NavmeshEdits* const edits = additions && additions->edits && !additions->edits->ignored.empty() ? additions->edits.get() : 0;
    for (unsigned int i = 0; additions && i < additions->solids.size(); ++i)
    {
        const NavmeshBox& box = additions->boxes[i];
        if (box.low.x <= cells.high[0] && box.high.x >= cells.low[0] && box.low.z <= cells.high[2] && box.high.z >= cells.low[2])
            near.push_back(i);
    }
    std::vector<Vec3> points;
    for (std::size_t i = 0; i < near.size(); ++i)
    {
        const NavmeshSolid& solid = i < own ? level.solids[near[i]] : additions->solids[near[i]];
        const int rank = layer == LayerSoldier ? solid.soldier : solid.vehicle;
        if (rank < 0 || (edits && edits->ignores(lower(solid.name), bodiesOf(layer))))
            continue;
        const NavmeshShape& shape = i < own ? level.shapes[rank] : *additions->shapes[rank];
        const float* const m = solid.place;
        points.resize(shape.points.size());
        for (std::size_t j = 0; j < points.size(); ++j)
        {
            const Vec3& p = shape.points[j];
            points[j].x = p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12];
            points[j].y = p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13];
            points[j].z = p.x * m[2] + p.y * m[6] + p.z * m[10] + m[14];
        }
        for (std::size_t j = 0; j < shape.materials.size(); ++j)
        {
            const Vec3 &a = points[shape.corners[j * 3]], &b = points[shape.corners[j * 3 + 1]], &c = points[shape.corners[j * 3 + 2]];
            if (std::max(a.x, std::max(b.x, c.x)) < cells.low[0] || std::min(a.x, std::min(b.x, c.x)) > cells.high[0]
                || std::max(a.z, std::max(b.z, c.z)) < cells.low[2] || std::min(a.z, std::min(b.z, c.z)) > cells.high[2])
                continue;
            // The engine's normal: (c - b) x (b - a).
            const Vec3 e = {c.x - b.x, c.y - b.y, c.z - b.z}, f = {b.x - a.x, b.y - a.y, b.z - a.z};
            const Vec3 n = {e.y * f.z - e.z * f.y, e.z * f.x - e.x * f.z, e.x * f.y - e.y * f.x};
            const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
            if (length < 1e-9f)
                continue;
            const unsigned short material = shape.materials[j];
            const float holds = layer != LayerSoldier ? vehicleHolds : material < m_holds.size() ? m_holds[material] : 0.8f;
            const bool slick = layer == LayerSoldier && material < m_slick.size() && m_slick[material];
            const unsigned char area = n.y / length < holds || layer == LayerBoat ? AreaClosed
                                       : !slick ? AreaStand : n.y / length < kLevel ? kAslant : kSlick;
            rcRasterizeTriangle(&context, &a.x, &b.x, &c.x, area, field, 1);
        }
    }
}

void NavmeshBuilder::addPlanks(rcContext& context, unsigned char bodies, const NavmeshEdits& edits, const Cells& cells, rcHeightfield& field) const
{
    for (std::size_t i = 0; i < edits.planks.size(); ++i)
    {
        Vec3 p[4];
        if (!(edits.planks[i].bodies & bodies) || !reaches(edits.planks[i], cells.low, cells.high, p))
            continue;
        rcRasterizeTriangle(&context, &p[0].x, &p[1].x, &p[2].x, AreaStand, field, 1);
        rcRasterizeTriangle(&context, &p[0].x, &p[2].x, &p[3].x, AreaStand, field, 1);
    }
}

// `bodies`: for whom, all of that layer or one of them.
bool NavmeshBuilder::fill(int layer, unsigned char bodies, const NavmeshAdditions* additions, const Cells& cells, rcHeightfield& field,
                          NavmeshSills& sills, std::string& error) const
{
    Context context;
    if (!rcCreateHeightfield(&context, field, cells.side, cells.side, cells.low, cells.high, cells.cell, cells.height))
    {
        error = context.error;
        return false;
    }
    addGround(context, layer, cells, field);
    addSolids(context, layer, additions, cells, field);
    if (additions && additions->edits && layer != LayerBoat)
        addPlanks(context, bodies, *additions->edits, cells, field);
    if (!context.error.empty())
    {
        error = context.error;
        return false;
    }
    const int step = stepOf(m_settings, layer, cells.height);
    const int height = cellsIn(layer == LayerSoldier ? m_settings.SoldierLying : layer == LayerBoat ? m_settings.BoatHeight
                               : std::min(m_settings.JeepHeight, std::min(m_settings.ArmourHeight, m_settings.TankHeight)), cells.height);
    const ByHand hand(additions, cells.low, cells.high, bodies);
    const auto open = [&]
    {
        for (int z = 0; z < field.height; ++z)
            for (int x = 0; x < field.width; ++x)
                for (rcSpan* span = field.spans[x + z * field.width]; span; span = span->next)
                {
                    if (span->area != RC_NULL_AREA)
                        continue;
                    const float atX = cells.low[0] + (x + 0.5f) * cells.cell, atZ = cells.low[2] + (z + 0.5f) * cells.cell;
                    const float atY = cells.low[1] + span->smax * cells.height;
                    // A floor that was laid holds up to its sides, and where a little of the ground sticks out of it.
                    if ((layer != LayerBoat && hand.onPlank(atX, atY, atZ)) || hand.on(atX, atY, atZ).opened)
                        span->area = AreaStand;
                }
    };
    if (hand.keeps())
        open();                                         // a floor like another: no sill to step over
    if (layer != LayerBoat)
        crossSills(field, height, step, cellsIn(m_settings.SillWidth * 0.5f, cells.cell), sills);
    closeEdges(field, height, step);
    if (hand.keeps())
        open();                                         // along a drop as well
    rcFilterWalkableLowHeightSpans(&context, height, field);
    return true;
}

bool NavmeshBuilder::cut(int body, const NavmeshAdditions* additions, const Cells& cells, rcCompactHeightfield& open,
                         NavmeshTile& out, std::string& error) const
{
    Context context;
    const int radius = cellsIn(radiusOf(body), cells.cell);
    const ByHand hand(additions, cells.low, cells.high, static_cast<unsigned char>(1 << body));
    std::vector<unsigned char> before;
    if (hand.keeps())
        before.assign(open.areas, open.areas + open.spanCount);
    if (!rcErodeWalkableArea(&context, radius, open))
    {
        error = context.error;
        return false;
    }
    const bool limited = additions && additions->crosses(cells.low[0], cells.low[2], cells.high[0], cells.high[2]);
    if (limited || hand.hasDabs() || hand.keeps())
        for (int z = 0; z < open.height; ++z)
            for (int x = 0; x < open.width; ++x)
            {
                const rcCompactCell& column = open.cells[x + z * open.width];
                if (!column.count)
                    continue;
                const float atX = cells.low[0] + (x + 0.5f) * cells.cell, atZ = cells.low[2] + (z + 0.5f) * cells.cell;
                const bool outside = limited && additions->inside(atX, atZ) == 0;
                for (unsigned int i = column.index; i < column.index + column.count; ++i)
                {
                    const float atY = cells.low[1] + open.spans[i].y * cells.height;
                    const ByHand::Word word = hand.on(atX, atY, atZ);
                    // The sides of a narrow floor are too near to its ends as well.
                    if (open.areas[i] == RC_NULL_AREA && !before.empty() && (word.opened || hand.onPlank(atX, atY, atZ, (radius + 1) * cells.cell)))
                        open.areas[i] = before[i];
                    if (open.areas[i] == RC_NULL_AREA || word.closed)
                        open.areas[i] = RC_NULL_AREA;
                    else
                        open.areas[i] = static_cast<unsigned char>(open.areas[i] | (outside ? kOutside : 0)
                            | (word.times == 2.0f ? kDear : word.times == 4.0f ? kDearer : word.times == 8.0f ? kDear | kDearer : 0));
                }
            }

    const bool soldier = body == BodySoldier;
    Contours contours(rcAllocContourSet());
    Polygons mesh(rcAllocPolyMesh());
    Detail detail(rcAllocPolyMeshDetail());
    if (!rcBuildDistanceField(&context, open)
        || !rcBuildRegions(&context, open, cells.border, soldier ? 64 : 36, 400)
        || !rcBuildContours(&context, open, 1.3f, 80, *contours)
        || !rcBuildPolyMesh(&context, *contours, DT_VERTS_PER_POLYGON, *mesh))
    {
        error = context.error;
        return false;
    }
    if (!mesh->npolys)
        return true;
    if (!rcBuildPolyMeshDetail(&context, *mesh, open, cells.cell * (soldier ? 12.0f : 6.0f), soldier ? 0.3f : 0.4f, *detail))
    {
        error = context.error;
        return false;
    }
    for (int i = 0; i < mesh->npolys; ++i)
    {
        const int area = mesh->areas[i];
        mesh->flags[i] = static_cast<unsigned short>(FlagOpen | (area & kOutside ? FlagOutside : 0) | (area & kDear ? FlagDear : 0)
                                                     | (area & kDearer ? FlagDearer : 0));
        mesh->areas[i] = static_cast<unsigned char>(area & kAreas);
    }

    dtNavMeshCreateParams params = dtNavMeshCreateParams();
    params.verts = mesh->verts;
    params.vertCount = mesh->nverts;
    params.polys = mesh->polys;
    params.polyAreas = mesh->areas;
    params.polyFlags = mesh->flags;
    params.polyCount = mesh->npolys;
    params.nvp = mesh->nvp;
    params.detailMeshes = detail->meshes;
    params.detailVerts = detail->verts;
    params.detailVertsCount = detail->nverts;
    params.detailTris = detail->tris;
    params.detailTriCount = detail->ntris;
    params.walkableHeight = heightOf(body);
    params.walkableRadius = radiusOf(body);
    params.walkableClimb = soldier ? m_settings.SoldierStep : m_settings.VehicleStep;
    rcVcopy(params.bmin, mesh->bmin);
    rcVcopy(params.bmax, mesh->bmax);
    params.cs = cells.cell;
    params.ch = cells.height;
    params.buildBvTree = true;
    unsigned char* data = 0;
    int size = 0;
    if (!dtCreateNavMeshData(&params, &data, &size))
    {
        error = "Detour refused the polygons of a square";
        return false;
    }
    const std::unique_ptr<unsigned char, void (*)(void*)> made(data, &dtFree);
    out.assign(data, data + size);
    return true;
}

bool NavmeshBuilder::build(int layer, int x, int z, const NavmeshAdditions* additions, NavmeshTile (&out)[kNavmeshBodies],
                           std::string& error) const
{
    try
    {
        return make(layer, x, z, additions, out, error);
    }
    catch (const std::bad_alloc&)
    {
        error = "no memory left";
        return false;
    }
}

bool NavmeshBuilder::make(int layer, int x, int z, const NavmeshAdditions* additions, NavmeshTile (&out)[kNavmeshBodies],
                          std::string& error) const
{
    const NavmeshGrid grid = gridOf(layer);
    Cells cells;
    cells.cell = layer == LayerSoldier ? m_settings.SoldierCell : m_settings.VehicleCell;
    cells.height = layer == LayerSoldier ? m_settings.SoldierCellHeight : m_settings.VehicleCellHeight;
    cells.border = static_cast<int>(border(layer) / cells.cell + 0.5f);
    cells.side = kSquare + 2 * cells.border;
    cells.low[0] = grid.originX + (x * kSquare - cells.border) * cells.cell;
    cells.low[2] = grid.originZ + (z * kSquare - cells.border) * cells.cell;
    cells.high[0] = cells.low[0] + cells.side * cells.cell;
    cells.high[2] = cells.low[2] + cells.side * cells.cell;

    // The same steps of height everywhere, so that neighbours meet.
    float least = 1e9f, most = -1e9f;
    const float half = m_scene.level.ground.step * 0.5f;
    for (float atZ = cells.low[2]; atZ < cells.high[2] + half; atZ += half)
        for (float atX = cells.low[0]; atX < cells.high[0] + half; atX += half)
        {
            const float ground = m_scene.groundAt(atX, atZ);
            least = std::min(least, ground);
            most = std::max(most, std::max(ground, m_scene.waterAt(atX, atZ)));
        }
    std::vector<unsigned int> near;
    m_scene.solidsIn(cells.low[0], cells.low[2], cells.high[0], cells.high[2], near);
    for (std::size_t i = 0; i < near.size(); ++i)
        most = std::max(most, m_scene.boxes()[near[i]].high.y);
    for (std::size_t i = 0; additions && i < additions->boxes.size(); ++i)
    {
        const NavmeshBox& box = additions->boxes[i];
        if (box.low.x <= cells.high[0] && box.high.x >= cells.low[0] && box.low.z <= cells.high[2] && box.high.z >= cells.low[2])
            most = std::max(most, box.high.y);
    }
    cells.low[1] = (std::floor(least / cells.height) - 4.0f) * cells.height;
    const auto cover = [&](unsigned char bodies)
    {
        const NavmeshEdits* const edits = additions ? additions->edits.get() : 0;
        float highest = most;
        for (std::size_t i = 0; edits && i < edits->planks.size(); ++i)
        {
            Vec3 p[4];
            if ((edits->planks[i].bodies & bodies) && reaches(edits->planks[i], cells.low, cells.high, p))
                highest = std::max(highest, std::max(p[0].y, p[2].y));      // over a ravine there may be nothing else as high
        }
        cells.high[1] = std::min(highest + 5.0f, cells.low[1] + (RC_SPAN_MAX_HEIGHT - 2) * cells.height);
    };

    const NavmeshMemory::Use memory(m_memory);
    Field field;
    NavmeshSills sills;
    // What is open or laid for some of them alone changes what lies around it: then each has a field of its own.
    const bool parts = ByHand(additions, cells.low, cells.high, bodiesOf(layer)).parts();
    const int step = stepOf(m_settings, layer, cells.height);
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        if (layerOf(body) != layer)
            continue;
        out[body].clear();
        if (!m_settings.makes(body))
            continue;
        if (!field || parts)
        {
            const unsigned char bodies = parts ? static_cast<unsigned char>(1 << body) : bodiesOf(layer);
            sills.clear();
            field.reset(rcAllocHeightfield());
            cover(bodies);
            if (!field || !fill(layer, bodies, additions, cells, *field, sills, error))
                return false;
        }
        Context context;
        Open open(rcAllocCompactHeightfield());
        if (!open || !rcBuildCompactHeightfield(&context, cellsIn(heightOf(body), cells.height), step, *field, *open))
        {
            error = context.error;
            return false;
        }
        cutSills(*field, sills, step, *open);
        if (layer == LayerSoldier)
        {
            std::vector<unsigned char> unsure(open->spanCount);
            cutSlickKerbs(*open, static_cast<int>(kSlickKerb / cells.height + 0.01f), unsure);
            setPostures(cells, *open);
            setBrinks(cells, *field, unsure, *open);
        }
        if (!cut(body, additions, cells, *open, out[body], error))
            return false;
        if (!out[body].empty())
        {
            dtMeshHeader* const header = reinterpret_cast<dtMeshHeader*>(&out[body][0]);
            header->x = x;
            header->y = z;
        }
    }
    return true;
}

// What lies near a drop, or where his feet slip. He is not so sure of them that he should run there.
void NavmeshBuilder::setBrinks(const Cells& cells, const rcHeightfield& field, const std::vector<unsigned char>& unsure,
                               rcCompactHeightfield& open) const
{
    static const int kX[4] = {-1, 0, 1, 0}, kZ[4] = {0, 1, 0, -1};
    const int step = stepOf(m_settings, LayerSoldier, cells.height), chest = cellsIn(1.2f, cells.height);
    std::vector<Place> edges, slips;
    const auto isBank = [&](int x, int z, int floor, int wayX, int wayZ)
    {
        const float metres = wayX && wayZ ? kBank * 0.7071f : kBank, height = cells.low[1] + floor * cells.height;
        const float atX = cells.low[0] + (x + 0.5f) * cells.cell, atZ = cells.low[2] + (z + 0.5f) * cells.cell;
        return height - m_scene.groundAt(atX, atZ) < 0.2f
            && height - m_scene.groundAt(atX + wayX * metres, atZ + wayZ * metres) > kSteep * kBank;
    };
    for (int z = 0; z < open.height; ++z)
        for (int x = 0; x < open.width; ++x)
        {
            const rcCompactCell& column = open.cells[x + z * open.width];
            for (unsigned int i = column.index; i < column.index + column.count; ++i)
            {
                bool edge = false;
                const Place place = {i, x, z, 0};
                if (unsure[i])
                    slips.push_back(place);
                for (int way = 0; way < 4 && !edge; ++way)
                    for (int turn = -1; turn < 2 && !edge && rcGetCon(open.spans[i], way) == RC_NOT_CONNECTED; ++turn)
                    {
                        const int wayX = kX[way] ? kX[way] : turn, wayZ = kZ[way] ? kZ[way] : turn, floor = open.spans[i].y;
                        edge = falls(field, x, z, floor, wayX, wayZ, step, chest, isBank(x, z, floor, wayX, wayZ) ? kSteep : kDrop);
                    }
                if (edge)
                    edges.push_back(place);
            }
        }
    warnAround(open, edges, cellsIn(m_settings.SoldierRadius + kBrink, cells.cell));
    warnAround(open, slips, cellsIn(m_settings.SoldierRadius, cells.cell));
}

// How he goes there, from the headroom around him.
void NavmeshBuilder::setPostures(const Cells& cells, rcCompactHeightfield& open) const
{
    const int standing = std::min(255, cellsIn(m_settings.SoldierStanding, cells.height));
    const int crouched = std::min(255, cellsIn(m_settings.SoldierCrouched, cells.height));
    for (int i = 0; i < open.spanCount; ++i)
        if (open.areas[i] == AreaStand)
            open.areas[i] = static_cast<int>(open.spans[i].h) >= standing ? AreaStand : static_cast<int>(open.spans[i].h) >= crouched ? AreaCrouch : AreaLie;
    std::vector<unsigned char> areas(open.spanCount);
    for (int round = cellsIn(m_settings.SoldierRadius, cells.cell); round > 0 && open.spanCount; --round)
    {
        areas.assign(open.areas, open.areas + open.spanCount);
        for (int z = 0; z < open.height; ++z)
            for (int x = 0; x < open.width; ++x)
            {
                const rcCompactCell& column = open.cells[x + z * open.width];
                for (unsigned int i = column.index; i < column.index + column.count; ++i)
                {
                    if (areas[i] < AreaStand || areas[i] > AreaLie)
                        continue;
                    for (int way = 0; way < 4; ++way)
                    {
                        const int link = rcGetCon(open.spans[i], way);
                        if (link == RC_NOT_CONNECTED)
                            continue;
                        const unsigned char other =
                            areas[open.cells[x + rcGetDirOffsetX(way) + (z + rcGetDirOffsetY(way)) * open.width].index + link];
                        if (other > open.areas[i] && other <= AreaLie)
                            open.areas[i] = other;
                    }
                }
            }
    }
}

} // namespace ai
} // namespace hfe
} // namespace dice

// [CHOSEN, not recovered] docs/smoke-volume.md
#include "SmokeVolume.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

namespace {

const int kCells = kAcross * kHigh * kAcross;
const int kStepX = 1, kStepY = kAcross, kStepZ = kAcross * kHigh;
const int kUnits = 10;                                          // of way to one cell straight on
const unsigned short kNone = 0xFFFF;
const float kSkyMetres = 2.5f;                                  // into a building, and a third of the sky is left
const int kInTheOpen = 2, kInRoom = 5;                          // smoke gathers in a room: so much of it is in a cell, and that less is left to come out of the windows
const int kCeiling = 16;                                        // cells up to the ceiling of a room, and not of a hangar
const float kMore = 0.6f;                                       // of all of it: what streams through a wall that has fallen

inline int at(int x, int y, int z) { return x + y * kStepY + z * kStepZ; }

float part(const Vec3& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

// Bit 0, 1, 2 of a cell: nothing gets from it to the next one along x, y, z.
class Walls
{
public:
    Walls(const Vec3& low, const std::vector<Vec3>& corners) : m_shut(kCells, 0)
    {
        for (std::size_t i = 0; i + 2 < corners.size(); i += 3)
            for (int axis = 0; axis < 3; ++axis)
                face(low, &corners[i], axis);
        chinks();
    }
    bool open(int cell, int axis) const { return !(m_shut[cell] & (1 << axis)); }
    unsigned char shut(int cell) const { return m_shut[cell]; }

private:
    // Which of the lines through the middles of the cells, along `axis`, go through this face, and between which two cells.
    void face(const Vec3& low, const Vec3* corner, int axis)
    {
        const int   u = (axis + 1) % 3, v = (axis + 2) % 3;
        const int   sizes[3] = { kAcross, kHigh, kAcross }, steps[3] = { kStepX, kStepY, kStepZ };
        float       p[3][3];                                    // u, v, axis, in cells from the middle of the first
        for (int k = 0; k < 3; ++k)
        {
            p[k][0] = (part(corner[k], u) - part(low, u)) / kCell - 0.5f;
            p[k][1] = (part(corner[k], v) - part(low, v)) / kCell - 0.5f;
            p[k][2] = (part(corner[k], axis) - part(low, axis)) / kCell - 0.5f;
        }
        const float area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
        if (!(std::fabs(area) > 1e-6f))
            return;
        const float lowU = (std::min)(p[0][0], (std::min)(p[1][0], p[2][0])), highU = (std::max)(p[0][0], (std::max)(p[1][0], p[2][0]));
        const float lowV = (std::min)(p[0][1], (std::min)(p[1][1], p[2][1])), highV = (std::max)(p[0][1], (std::max)(p[1][1], p[2][1]));
        const int   fromU = static_cast<int>(std::ceil((std::max)(lowU - 1e-3f, 0.0f))), toU = static_cast<int>(std::floor((std::min)(highU + 1e-3f, sizes[u] - 1.0f)));
        const int   fromV = static_cast<int>(std::ceil((std::max)(lowV - 1e-3f, 0.0f))), toV = static_cast<int>(std::floor((std::min)(highV + 1e-3f, sizes[v] - 1.0f)));
        for (int b = fromV; b <= toV; ++b)
            for (int a = fromU; a <= toU; ++a)
            {
                float share[3];
                bool  within = true;
                for (int k = 0; k < 3 && within; ++k)
                {
                    const float* const one = p[(k + 1) % 3];
                    const float* const two = p[(k + 2) % 3];
                    share[k] = ((two[0] - one[0]) * (b - one[1]) - (two[1] - one[1]) * (a - one[0])) / area;
                    within = share[k] >= -1e-4f;                // two faces that share an edge leave no line between them
                }
                if (!within)
                    continue;
                const float here = share[0] * p[0][2] + share[1] * p[1][2] + share[2] * p[2][2];
                const int   cell = static_cast<int>(std::floor(here));
                if (cell < 0 || cell >= sizes[axis] - 1)
                    continue;
                m_shut[cell * steps[axis] + a * steps[u] + b * steps[v]] |= static_cast<unsigned char>(1 << axis);
            }
    }

    // One open cell in a wall that is shut all around it is where two walls do not quite meet, and no window.
    void chinks()
    {
        const std::vector<unsigned char> was(m_shut);
        const int steps[3] = { kStepX, kStepY, kStepZ };
        for (int z = 1; z < kAcross - 1; ++z)
            for (int y = 1; y < kHigh - 1; ++y)
                for (int x = 1; x < kAcross - 1; ++x)
                {
                    const int cell = at(x, y, z);
                    for (int axis = 0; axis < 3; ++axis)
                    {
                        const int u = steps[(axis + 1) % 3], v = steps[(axis + 2) % 3], bit = 1 << axis;
                        if (!(was[cell] & bit) && (was[cell - u] & was[cell + u] & was[cell - v] & was[cell + v] & bit))
                            m_shut[cell] |= static_cast<unsigned char>(bit);
                    }
                }
    }

    std::vector<unsigned char> m_shut;
};

// Heaps in its outline, that no cloud of smoke is without: units of way that a place is nearer or farther. Whole numbers all along, by the cells of the world: every computer has the same.
int scattered(int x, int y, int z)
{
    unsigned h = static_cast<unsigned>(x) * 0x8DA6B343u ^ static_cast<unsigned>(y) * 0xD8163841u ^ static_cast<unsigned>(z) * 0xCB1AB31Fu;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u;
    return static_cast<int>((h ^ h >> 15) & 1023u);
}
// K. Perlin's noise in 256ths, from about -200 to 200, `wide` sixteenths of a cell from one corner to the next.
int noise(const int* cell, int wide, int which)
{
    int first[3], part[3], eased[3];
    for (int axis = 0; axis < 3; ++axis)
    {
        const int at = cell[axis] * 16 + 8 + which * 37;
        first[axis] = at >= 0 ? at / wide : -((-at + wide - 1) / wide);
        const int f = (at - first[axis] * wide) * 256 / wide;
        part[axis] = f;
        eased[axis] = (f * f * (768 - 2 * f)) >> 16;
    }
    int corner[8];
    for (int k = 0; k < 8; ++k)
    {
        const int dx = k & 1, dy = k >> 1 & 1, dz = k >> 2;
        const int a = part[0] - dx * 256, b = part[1] - dy * 256, c = part[2] - dz * 256, edge = scattered(first[0] + dx, first[1] + dy + which * 101, first[2] + dz) >> 6;
        const int one = edge < 8 ? a : b, two = edge < 4 ? b : edge == 12 || edge == 14 ? a : c;
        corner[k] = (edge & 1 ? -one : one) + (edge & 2 ? -two : two);
    }
    const auto between = [](int a, int b, int share) { return (a * (256 - share) + b * share) / 256; };
    const int low = between(between(corner[0], corner[1], eased[0]), between(corner[2], corner[3], eased[0]), eased[1]);
    const int top = between(between(corner[4], corner[5], eased[0]), between(corner[6], corner[7], eased[0]), eased[1]);
    return between(low, top, eased[2]);
}
// Heaps of 3.5 m with smaller ones on them, and of 1.6 m with theirs: 3 m out of the outline or into it at the most.
int heapsAt(const int* cell)
{
    const auto much = [](int sum) { return (std::min)((std::max)(sum * 9 / 5, -256), 256); };          // nearly as often far from the mean as beside it
    return (much(noise(cell, 224, 1) + noise(cell, 112, 2) / 2 + noise(cell, 56, 3) / 4) * 78 + much(noise(cell, 104, 5) + noise(cell, 52, 6) / 2) * 42) / 256;
}
// The same for every second cell of the world, and between those: as smooth, and an eighth of the work.
class Heaps
{
public:
    explicit Heaps(const int* corner) : m_known(kWide * kTall * kWide, static_cast<short>(kUnknown))
    {
        for (int axis = 0; axis < 3; ++axis) m_first[axis] = half(corner[axis]);
    }
    int at(const int* cell)
    {
        int sum = 0;
        for (int k = 0; k < 8; ++k) sum += point(half(cell[0] + (k & 1)), half(cell[1] + (k >> 1 & 1)), half(cell[2] + (k >> 2)));
        return sum / 8;
    }

private:
    enum { kWide = kAcross / 2 + 2, kTall = kHigh / 2 + 2, kUnknown = 0x7FFF };
    static int half(int cell) { return cell >= 0 ? cell / 2 : -((1 - cell) / 2); }
    int point(int x, int y, int z)
    {
        short& known = m_known[((z - m_first[2]) * kTall + (y - m_first[1])) * kWide + (x - m_first[0])];
        if (known == kUnknown)
        {
            const int cell[3] = { 2 * x, 2 * y, 2 * z };
            known = static_cast<short>(heapsAt(cell));
        }
        return known;
    }

    int                m_first[3];
    std::vector<short> m_known;
};

// One of the 26 steps to a cell beside.
struct Step
{
    int x, y, z, by, units, adrift;             // `adrift`: units where nothing holds it up, or down
    int way[3];                                 // the axes that it goes along, `ways` of them
    int ways;
};

// Straight on, or along two or three axes at once, which takes that no corner is cut: every way around it has to be open.
bool leads(const Walls& walls, int cell, const Step& step)
{
    const int steps[3] = { kStepX, kStepY, kStepZ }, sign[3] = { step.x, step.y, step.z };
    static const int orders[6][3] = { { 0, 1, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 1, 0, 2 }, { 0, 2, 1 }, { 2, 1, 0 } };
    const int tries = step.ways == 1 ? 1 : step.ways == 2 ? 2 : 3;
    for (int t = 0; t < tries; ++t)
    {
        int here = cell;
        for (int k = 0; k < step.ways; ++k)
        {
            const int axis = step.way[step.ways == 3 ? orders[t][k] : (k + t) % step.ways];
            const int next = here + sign[axis] * steps[axis];
            if (!walls.open((std::min)(here, next), axis))
                return false;
            here = next;
        }
    }
    return true;
}

std::vector<Step> stepsOf(const Making& making)
{
    const float cold = (std::max)(-making.heat, 0.0f), hot = (std::max)(making.heat, 0.0f);
    const float up = 1.0f + 2.4f * cold - 0.6f * hot, down = 1.0f - 0.6f * cold + 1.5f * hot;
    const float wind = std::sqrt(making.windX * making.windX + making.windZ * making.windZ), blows = 0.35f * (std::min)(wind / 10.0f, 1.0f);
    std::vector<Step> out;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
            {
                if (!x && !y && !z)
                    continue;
                Step step = { x, y, z, at(x, y, z), 0, 0, { 0, 0, 0 }, 0 };
                if (x) step.way[step.ways++] = 0;
                if (y) step.way[step.ways++] = 1;
                if (z) step.way[step.ways++] = 2;
                const float high = y > 0 ? up : y < 0 ? down : 0.0f, flat = std::sqrt(static_cast<float>(x * x + z * z));
                float       length = std::sqrt(flat * flat + high * high);
                if (flat > 0.0f && wind > 0.1f)
                    length *= 1.0f - blows * (x * making.windX + z * making.windZ) / (flat * wind);
                step.units = (std::max)(static_cast<int>(length * kUnits + 0.5f), 3);
                step.adrift = y ? step.units : (std::max)(static_cast<int>(length * (1.0f + 2.4f * cold + 1.5f * hot) * kUnits + 0.5f), 3);
                out.push_back(step);
            }
    return out;
}

// Whether the way from a to b goes through a face.
bool cut(const Vec3& a, const Vec3& b, const Vec3* corner)
{
    const float d[3] = { b.x - a.x, b.y - a.y, b.z - a.z };
    const float e[3] = { corner[1].x - corner[0].x, corner[1].y - corner[0].y, corner[1].z - corner[0].z }, f[3] = { corner[2].x - corner[0].x, corner[2].y - corner[0].y, corner[2].z - corner[0].z };
    const float p[3] = { d[1] * f[2] - d[2] * f[1], d[2] * f[0] - d[0] * f[2], d[0] * f[1] - d[1] * f[0] };
    const float turn = e[0] * p[0] + e[1] * p[1] + e[2] * p[2];
    if (std::fabs(turn) < 1e-9f)
        return false;
    const float s[3] = { a.x - corner[0].x, a.y - corner[0].y, a.z - corner[0].z };
    const float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / turn;
    const float q[3] = { s[1] * e[2] - s[2] * e[1], s[2] * e[0] - s[0] * e[2], s[0] * e[1] - s[1] * e[0] };
    const float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / turn, t = (f[0] * q[0] + f[1] * q[1] + f[2] * q[2]) / turn;
    return u >= 0.0f && v >= 0.0f && u + v <= 1.0f && t >= 0.0f && t <= 1.0f;
}

// The cell that it comes out into: the nearest one whose middle nothing hides from a hand's breadth over the source.
int firstCell(const Vec3& low, const Vec3& source, const std::vector<Vec3>& corners)
{
    const Vec3 from = { source.x, source.y + 0.1f, source.z };
    std::vector<Vec3> near;
    for (std::size_t i = 0; i + 2 < corners.size(); i += 3)
    {
        bool beside = true;
        for (int axis = 0; axis < 3 && beside; ++axis)
        {
            const float a = part(corners[i], axis), b = part(corners[i + 1], axis), c = part(corners[i + 2], axis), middle = part(from, axis);
            beside = (std::min)(a, (std::min)(b, c)) <= middle + 1.0f && (std::max)(a, (std::max)(b, c)) >= middle - 1.0f;
        }
        if (beside) near.insert(near.end(), corners.begin() + i, corners.begin() + i + 3);
    }
    int   best = -1;
    float nearest = 1e9f;
    const int cx = static_cast<int>((from.x - low.x) / kCell), cy = static_cast<int>((from.y - low.y) / kCell), cz = static_cast<int>((from.z - low.z) / kCell);
    for (int z = cz - 2; z <= cz + 2; ++z)
        for (int y = cy - 2; y <= cy + 2; ++y)
            for (int x = cx - 2; x <= cx + 2; ++x)
            {
                const Vec3  middle = { low.x + (x + 0.5f) * kCell, low.y + (y + 0.5f) * kCell, low.z + (z + 0.5f) * kCell };
                const float dx = middle.x - from.x, dy = middle.y - from.y, dz = middle.z - from.z, away = dx * dx + dy * dy + dz * dz;
                if (away >= nearest)
                    continue;
                bool free = true;
                for (std::size_t i = 0; i < near.size() && free; i += 3) free = !cut(from, middle, &near[i]);
                if (!free)
                    continue;
                nearest = away;
                best = at(x, y, z);
            }
    return best >= 0 ? best : at(cx, cy, cz);
}

float smooth(float from, float to, float value)
{
    const float share = (std::min)((std::max)((value - from) / (to - from), 0.0f), 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

} // namespace

void Volume::make(const Making& making, const std::vector<Vec3>& corners, const Volume* before, float held)
{
    // On a grid of the world, so that two computers that have it a finger's breadth apart nearly always take the same cells.
    m_low.x = (std::floor(making.from.x / kCell) - kAcross / 2) * kCell;
    m_low.y = (std::floor(making.from.y / kCell) - kBelow) * kCell;
    m_low.z = (std::floor(making.from.z / kCell) - kAcross / 2) * kCell;
    m_from = making.from;
    m_texels.assign(kCells * kBytes, 0);
    for (std::size_t i = 0; i < m_texels.size(); i += kBytes) m_texels[i] = 255;
    m_amounts.assign(1, 0.0f);
    const Span none = { { 255, 255, 255 }, { 0, 0, 0 } };
    m_spans.assign(256, none);
    m_reach = 0.0f;
    m_full = 1.0f;
    if (before && (!before->made() || before->m_low.x != m_low.x || before->m_low.y != m_low.y || before->m_low.z != m_low.z)) before = 0;
    const float    all = kInTheOpen * (std::max)(making.cubic, 1.0f) / (kCell * kCell * kCell);
    const unsigned wanted = static_cast<unsigned>(before ? before->amountAt(held) + kMore * all : all);

    const Walls             walls(m_low, corners);
    const int               first = firstCell(m_low, making.from, corners);
    m_start = Vec3{ m_low.x + (first / kStepX % kAcross + 0.5f) * kCell, m_low.y + (first / kStepY % kHigh + 0.5f) * kCell, m_low.z + (first / kStepZ % kAcross + 0.5f) * kCell };
    Making                  blown = making;                     // no wind blows under a roof
    for (int over = first; over / kStepY % kHigh < kHigh - 1; over += kStepY)
        if (!walls.open(over, 1)) blown.windX = blown.windZ = 0.0f;
    if (before)
    {
        blown.windX = before->m_windX;
        blown.windZ = before->m_windZ;
    }
    m_windX = blown.windX;
    m_windZ = blown.windZ;
    const std::vector<Step> steps = stepsOf(blown);
    int                     longest = 0;
    for (const Step& step : steps) longest = (std::max)(longest, (std::max)(step.units, step.adrift));
    std::vector<unsigned short>    ways(kCells, kNone);
    std::vector<std::vector<int> > ring(longest + 1);           // the cells that are so far away, from the way that is being looked at on
    const float metres = kCell / kUnits;                        // of one unit
    unsigned    found = 0, waiting = 0, last = 0;
    // Those that it had before: all that are out go on together from where the front is, the others when it is their turn.
    const unsigned             front = before ? static_cast<unsigned>((std::max)(held, 0.0f) / metres + 0.5f) : 0u;
    std::vector<unsigned char> had;                             // the byte of each, and one more; 0: none
    std::vector<std::pair<unsigned, int> > later;               // way, cell
    if (before)
    {
        had.assign(kCells, 0);
        for (int cell = 0; cell < kCells; ++cell)
        {
            const unsigned char* const texel = &before->m_texels[cell * kBytes];
            if (!texel[1])
                continue;
            const unsigned way = static_cast<unsigned>(texel[0] * kWayStep / metres + 0.5f);
            had[cell] = static_cast<unsigned char>((std::min)(texel[0] + 1, 255));
            ways[cell] = static_cast<unsigned short>((std::max)(way, front));
            if (way <= front)
            {
                ring[front % ring.size()].push_back(cell);
                ++waiting;
            }
            else
                later.push_back(std::make_pair(way, cell));
        }
        std::sort(later.begin(), later.end(), [](const std::pair<unsigned, int>& a, const std::pair<unsigned, int>& b) { return a.first > b.first; });
    }
    if (!waiting)
    {
        ways[first] = static_cast<unsigned short>(front);
        ring[front % ring.size()].push_back(first);
        waiting = 1;
    }
    bool        open = false;                                   // it does get out
    std::vector<int>           reached;
    std::vector<unsigned char> takes(kCells, static_cast<unsigned char>(kInTheOpen));
    for (int z = 0; z < kAcross && !making.room; ++z)
        for (int x = 0; x < kAcross; ++x)
            for (int y = kHigh - 1, above = kCeiling; y >= 0; --y)
            {
                above = walls.open(at(x, y, z), 1) ? above + 1 : 0;
                if (above < kCeiling) takes[at(x, y, z)] = static_cast<unsigned char>(kInRoom);
            }
    for (unsigned way = front; waiting || !later.empty(); ++way)
    {
        std::vector<int>& now = ring[way % ring.size()];
        for (; !later.empty() && later.back().first <= way; later.pop_back(), ++waiting) now.push_back(later.back().second);
        for (std::size_t i = 0; i < now.size(); ++i)            // a step takes one unit at least, so nothing is added to this one
        {
            const int cell = now[i];
            --waiting;
            if (ways[cell] != way)
                continue;                                       // there was a shorter one
            reached.push_back(cell);
            found += takes[cell];
            last = way;
            const int  x = cell % kAcross, y = cell / kStepY % kHigh, z = cell / kStepZ;
            // Cold smoke runs along a floor and falls where there is none; hot smoke runs along a ceiling and rises where there is none.
            const bool adrift = making.heat < 0.0f ? y > 0 && walls.open(cell - kStepY, 1) : making.heat > 0.0f && walls.open(cell, 1);
            for (const Step& step : steps)
            {
                if (x + step.x < 0 || x + step.x >= kAcross || y + step.y < 0 || y + step.y >= kHigh || z + step.z < 0 || z + step.z >= kAcross)
                    continue;
                const int      next = cell + step.by;
                const unsigned there = way + (adrift ? step.adrift : step.units);
                if (there >= ways[next] || !leads(walls, cell, step))
                    continue;
                ways[next] = static_cast<unsigned short>(there);
                ring[there % ring.size()].push_back(next);
                ++waiting;
            }
        }
        now.clear();
        // Four times as many cells as there is smoke: its edge is thin and wide. A byte holds no more than so much.
        if ((found >= (making.room ? 1 : 4) * wanted && way * metres > 1.0f) || (way + 1) * metres >= 254 * kWayStep)
        {
            open = true;
            break;
        }
    }
    float       known = (last + 1) * metres;

    std::vector<unsigned> counts(256, 0);
    const int corner[3] = { static_cast<int>(std::floor(m_low.x / kCell + 0.5f)), static_cast<int>(std::floor(m_low.y / kCell + 0.5f)), static_cast<int>(std::floor(m_low.z / kCell + 0.5f)) };
    Heaps heaps(corner);
    for (const int cell : reached)
    {
        const int here[3] = { cell % kAcross, cell / kStepY % kHigh, cell / kStepZ };
        int       way = ways[cell];
        // One that has not got nearer keeps its place in the outline.
        const bool kept = before && had[cell] && way >= static_cast<int>((had[cell] - 1) * kWayStep / metres + 0.5f);
        if (!making.room && !kept)
        {
            // None at the source, all of them three metres from it.
            const int of[3] = { corner[0] + here[0], corner[1] + here[1], corner[2] + here[2] };
            way = (std::max)(way - heaps.at(of) * (std::min)(way, 120) / 120, before ? static_cast<int>(front) + 4 : 0);
        }
        const unsigned byte = kept ? had[cell] - 1u : (std::min)(static_cast<unsigned>(way * metres / kWayStep + 0.5f), 254u);
        if (!open) known = (std::max)(known, (byte + 1) * kWayStep);
        m_texels[cell * kBytes] = static_cast<unsigned char>(byte);
        m_texels[cell * kBytes + 1] = 255;
        counts[byte] += takes[cell];
        Span& span = m_spans[byte];
        for (int axis = 0; axis < 3; ++axis)
        {
            span.low[axis] = static_cast<unsigned char>((std::min)(static_cast<int>(span.low[axis]), here[axis]));
            span.high[axis] = static_cast<unsigned char>((std::max)(static_cast<int>(span.high[axis]), here[axis]));
        }
    }
    for (int i = 1; i < 256; ++i)
        for (int axis = 0; axis < 3; ++axis)
        {
            m_spans[i].low[axis] = (std::min)(m_spans[i].low[axis], m_spans[i - 1].low[axis]);
            m_spans[i].high[axis] = (std::max)(m_spans[i].high[axis], m_spans[i - 1].high[axis]);
        }
    // How much of it there is with the front at each place; it stops where that is enough.
    const int most = static_cast<int>((known + (open ? 0.0f : kEdge + 0.5f)) / kWayStep);
    for (int at = 1; at <= most && m_amounts.back() < wanted; ++at)
    {
        const float front = at * kWayStep, edge = edgeOf(front);
        double      sum = 0.0;
        for (int byte = 0; byte < 255 && byte < at; ++byte) sum += counts[byte] * static_cast<double>(thickOf((at - byte) * kWayStep / edge));
        m_amounts.push_back(static_cast<float>(sum));
    }
    m_reach = (m_amounts.size() - 1) * kWayStep;
    if (!open && m_amounts.back() < wanted)                     // a room that it does not get out of
        m_full = (std::min)(static_cast<float>(wanted) / (std::max)(kInTheOpen * static_cast<unsigned>(reached.size()), 1u), 2.0f);
    if (before) m_full = (std::max)(m_full, before->m_full);    // it does not thin out from one moment to the next
    if (making.room)
        for (int i = 0; i < kCells; ++i) m_texels[i * kBytes + 2] = walls.shut(i);
    // The sky: all of it where nothing is above, and from there on through doors and windows, less with each cell.
    std::vector<int> bright;
    if (!making.room)
    for (const int cell : reached)
    {
        bool open = true;
        for (int over = cell; open && over / kStepY % kHigh < kHigh - 1; over += kStepY) open = walls.open(over, 1);
        if (!open)
            continue;
        m_texels[cell * kBytes + 2] = 255;
        bright.push_back(cell);
    }
    for (int away = 1; !bright.empty() && away < 40; ++away)
    {
        const unsigned char left = static_cast<unsigned char>(255.0f * std::exp(-away * kCell / kSkyMetres));
        std::vector<int>    next;
        for (const int cell : bright)
        {
            const int here[3] = { cell % kAcross, cell / kStepY % kHigh, cell / kStepZ }, sizes[3] = { kAcross, kHigh, kAcross }, by[3] = { kStepX, kStepY, kStepZ };
            for (int axis = 0; axis < 3; ++axis)
                for (int side = -1; side <= 1; side += 2)
                {
                    if (here[axis] + side < 0 || here[axis] + side >= sizes[axis])
                        continue;
                    const int            beside = cell + side * by[axis];
                    unsigned char* const texel = &m_texels[beside * kBytes];
                    if (!texel[1] || texel[2] || !walls.open((std::min)(cell, beside), axis))
                        continue;
                    texel[2] = left;
                    next.push_back(beside);
                }
        }
        bright.swap(next);
    }
    // The cells beside it that it does not get to: their way is that of the nearest one that it gets to, and so is their sky.
    for (const int cell : reached)
    {
        const int x = cell % kAcross, y = cell / kStepY % kHigh, z = cell / kStepZ;
        for (const Step& step : steps)
        {
            if (x + step.x < 0 || x + step.x >= kAcross || y + step.y < 0 || y + step.y >= kHigh || z + step.z < 0 || z + step.z >= kAcross)
                continue;
            unsigned char* const beside = &m_texels[(cell + step.by) * kBytes];
            const unsigned char  mine = m_texels[cell * kBytes];
            if (beside[1] || mine >= beside[0])
                continue;
            beside[0] = mine;
            if (!making.room) beside[2] = m_texels[cell * kBytes + 2];
        }
    }
}

bool parted(const Cells& cells, const Vec3& a, const Vec3& b)
{
    if (!cells.texels)
        return false;
    // From cell to cell, always over the side that comes first.
    const int sizes[3] = { kAcross, kHigh, kAcross }, steps[3] = { kStepX, kStepY, kStepZ };
    int       here[3], there[3], cell = 0, crossings = 0;
    float     next[3], each[3];                 // shares of the way
    for (int axis = 0; axis < 3; ++axis)
    {
        const float from = (part(a, axis) - part(cells.low, axis)) / kCell, to = (part(b, axis) - part(cells.low, axis)) / kCell;
        here[axis] = static_cast<int>(std::floor(from));
        there[axis] = static_cast<int>(std::floor(to));
        if (here[axis] < 0 || here[axis] >= sizes[axis] || there[axis] < 0 || there[axis] >= sizes[axis])
            return false;
        cell += here[axis] * steps[axis];
        crossings += std::abs(there[axis] - here[axis]);
        const float way = to - from;
        each[axis] = std::fabs(way) > 1.0e-6f ? 1.0f / std::fabs(way) : 1.0e9f;
        next[axis] = std::fabs(way) > 1.0e-6f ? (way > 0.0f ? here[axis] + 1 - from : from - here[axis]) * each[axis] : 1.0e9f;
    }
    for (; crossings > 0; --crossings)
    {
        int axis = next[0] <= next[1] ? 0 : 1;
        if (next[2] < next[axis]) axis = 2;
        const bool on = there[axis] > here[axis];
        const int  after = cell + (on ? steps[axis] : -steps[axis]);
        if (cells.texels[(std::min)(cell, after) * kBytes + 2] & (1 << axis))
            return true;
        here[axis] += on ? 1 : -1;
        if (here[axis] == there[axis]) next[axis] = 1.0e9f;
        else next[axis] += each[axis];
        cell = after;
    }
    return false;
}

void clearAbout(const Cells& cells, const Vec3& place, float most, float (&low)[3], float (&high)[3])
{
    const int sizes[3] = { kAcross, kHigh, kAcross }, steps[3] = { kStepX, kStepY, kStepZ };
    int       here[3];
    float     within[3];                        // metres from the lower side of its cell
    bool      known = cells.texels != 0;
    for (int axis = 0; axis < 3; ++axis)
    {
        low[axis] = high[axis] = most;
        const float from = part(place, axis) - part(cells.low, axis);
        here[axis] = static_cast<int>(std::floor(from / kCell));
        within[axis] = from - here[axis] * kCell;
        known = known && here[axis] >= 0 && here[axis] < sizes[axis];
    }
    if (!known)
        return;
    const int cell = at(here[0], here[1], here[2]);
    for (int axis = 0; axis < 3; ++axis)
    {
        const unsigned char side = static_cast<unsigned char>(1 << axis);
        float gap = within[axis];
        for (int i = here[axis], one = cell; gap < most && i > 0; --i, gap += kCell)
        {
            one -= steps[axis];
            if (cells.texels[one * kBytes + 2] & side) { low[axis] = gap; break; }
        }
        gap = kCell - within[axis];
        for (int i = here[axis], one = cell; gap < most && i < sizes[axis] - 1; ++i, one += steps[axis], gap += kCell)
            if (cells.texels[one * kBytes + 2] & side) { high[axis] = gap; break; }
    }
}

float Volume::frontAt(float share) const
{
    if (!made() || !(share > 0.0f) || m_amounts.size() < 2)
        return 0.0f;
    if (share >= 1.0f)
        return m_reach;
    const float       wanted = share * m_amounts.back();
    const std::size_t after = std::upper_bound(m_amounts.begin(), m_amounts.end(), wanted) - m_amounts.begin();
    if (after >= m_amounts.size())
        return m_reach;
    const float before = m_amounts[after - 1], with = m_amounts[after];
    return (after - 1 + (with > before ? (wanted - before) / (with - before) : 1.0f)) * kWayStep;
}

float Volume::amountAt(float front) const
{
    if (m_amounts.size() < 2 || !(front > 0.0f))
        return 0.0f;
    const float       at = (std::min)(front / kWayStep, static_cast<float>(m_amounts.size() - 1));
    const std::size_t below = static_cast<std::size_t>(at), above = (std::min)(below + 1, m_amounts.size() - 1);
    return m_amounts[below] + (m_amounts[above] - m_amounts[below]) * (at - below);
}

float Volume::frontWith(float amount) const { return m_amounts.size() < 2 ? 0.0f : frontAt(amount / (std::max)(m_amounts.back(), 1.0f)); }

void Volume::box(float way, Vec3& low, Vec3& high) const
{
    low = high = m_from;
    if (!made() || !(way > 0.0f))
        return;
    const Span& span = m_spans[(std::min)(static_cast<int>(way / kWayStep) + 1, 254)];
    if (span.low[0] > span.high[0])
        return;
    low = Vec3{ m_low.x + span.low[0] * kCell, m_low.y + span.low[1] * kCell, m_low.z + span.low[2] * kCell };
    high = Vec3{ m_low.x + (span.high[0] + 1) * kCell, m_low.y + (span.high[1] + 1) * kCell, m_low.z + (span.high[2] + 1) * kCell };
}

float leftByHoles(const Vec3& place, const Moment& now)
{
    float left = 1.0f;
    for (int i = 0; i < now.holeCount && left > 0.0f; ++i)
    {
        const Hole& hole = now.holes[i];
        const float bx = hole.b.x - hole.a.x, by = hole.b.y - hole.a.y, bz = hole.b.z - hole.a.z, px = place.x - hole.a.x, py = place.y - hole.a.y, pz = place.z - hole.a.z;
        const float length = bx * bx + by * by + bz * bz;
        const float along = length > 0.0f ? (std::min)((std::max)((px * bx + py * by + pz * bz) / length, 0.0f), 1.0f) : 0.0f;
        const float dx = px - along * bx, dy = py - along * by, dz = pz - along * bz;
        left *= 1.0f - hole.left * (1.0f - smooth(0.6f * hole.radius, hole.radius, std::sqrt(dx * dx + dy * dy + dz * dz)));
    }
    return left;
}

float thickAt(const Cells& cells, const Vec3& place, const Moment& now)
{
    if (!cells.texels || !(now.front > 0.0f) || !(now.thick > 0.0f) || !(now.lasts > 0.0f))
        return 0.0f;
    const float x = (place.x - cells.low.x) / kCell - 0.5f, y = (place.y - cells.low.y) / kCell - 0.5f, z = (place.z - cells.low.z) / kCell - 0.5f;
    if (!(x >= 0.0f && y >= 0.0f && z >= 0.0f && x < kAcross - 1 && y < kHigh - 1 && z < kAcross - 1))
        return 0.0f;
    const int   ix = static_cast<int>(x), iy = static_cast<int>(y), iz = static_cast<int>(z);
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    float       way = 0.0f, gets = 0.0f;
    for (int k = 0; k < 8; ++k)
    {
        const float share = (k & 1 ? fx : 1.0f - fx) * (k & 2 ? fy : 1.0f - fy) * (k & 4 ? fz : 1.0f - fz);
        const unsigned char* const texel = &cells.texels[at(ix + (k & 1), iy + (k >> 1 & 1), iz + (k >> 2)) * kBytes];
        way += share * texel[0];
        gets += share * texel[1];
    }
    const float open = smooth(0.35f, 0.65f, gets / 255.0f);
    if (!(open > 0.0f))
        return 0.0f;
    const float share = (std::min)((now.front - way * kWayStep) / edgeOf(now.front), 1.0f);
    const float thick = thickOf(torn(share, now.lasts)) * now.lasts * open * now.thick * cells.full;
    return thick > 0.0f && now.holeCount ? thick * leftByHoles(place, now) : thick;
}

float between(const Cells& cells, const Vec3& from, const Vec3& to, const Moment& now, float step)
{
    if (!cells.texels || !(now.front > 0.0f))
        return 0.0f;
    // Only the part of the way that is within the cells.
    const float d[3] = { to.x - from.x, to.y - from.y, to.z - from.z }, size[3] = { kAcross * kCell, kHigh * kCell, kAcross * kCell };
    float       begin = 0.0f, end = 1.0f;
    for (int axis = 0; axis < 3; ++axis)
    {
        const float start = part(from, axis) - part(cells.low, axis);
        if (std::fabs(d[axis]) < 1e-6f)
        {
            if (start < 0.0f || start > size[axis])
                return 0.0f;
            continue;
        }
        float in = -start / d[axis], out = (size[axis] - start) / d[axis];
        if (in > out) std::swap(in, out);
        begin = (std::max)(begin, in);
        end = (std::min)(end, out);
    }
    if (!(end > begin))
        return 0.0f;
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * (end - begin);
    const int   parts = (std::max)(static_cast<int>(length / step) + 1, 1);
    float       sum = 0.0f;
    for (int i = 0; i < parts; ++i)
    {
        const float t = begin + (end - begin) * (i + 0.5f) / parts;
        const Vec3  place = { from.x + d[0] * t, from.y + d[1] * t, from.z + d[2] * t };
        sum += thickAt(cells, place, now);
    }
    return sum * length / parts;
}

float edgeOf(float front) { return (std::min)(kEdge, 0.55f * front + 0.15f); }

// The mean of SmokeThick() in openbf2_smokelook.fxh over all its noise, within three hundredths at every share (docs/smoke-volume.md, "What is drawn and what hides").
float thickOf(float share)
{
    if (!(share > 0.0f)) return 0.0f;
    const float twice = (std::min)(share, 1.0f) * (std::min)(share, 1.0f);
    return twice * twice;
}

float leftOf(float metres, float clear) { return std::exp(-3.0f * metres / (std::max)(clear, 0.1f)); }

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

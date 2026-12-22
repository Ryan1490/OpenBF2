// [CHOSEN, not recovered] See MinimapFile.h and docs/maps.md.

#include "MinimapFile.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace minimap {
namespace {

const int kHeader = 128;
const int kRim = 2;             // points at the edge of the level that were seen half beside it

void number(std::vector<unsigned char>& bytes, std::size_t at, unsigned value)
{
    for (int i = 0; i < 4; ++i)
        bytes[at + i] = static_cast<unsigned char>(value >> (8 * i));
}

float channel(unsigned colour, int which) { return static_cast<float>((colour >> (16 - 8 * which)) & 255u); }

// 5, 6 and 5 bits, and back to 0 to 255.
unsigned packed(const float* c)
{
    const auto part = [](float value, int most) {
        const int whole = static_cast<int>(value * most / 255.0f + 0.5f);
        return static_cast<unsigned>((std::max)(0, (std::min)(most, whole)));
    };
    return part(c[0], 31) << 11 | part(c[1], 63) << 5 | part(c[2], 31);
}

void unpacked(unsigned value, float* c)
{
    const unsigned r = value >> 11, g = value >> 5 & 63u, b = value & 31u;
    c[0] = static_cast<float>(r << 3 | r >> 2);
    c[1] = static_cast<float>(g << 2 | g >> 4);
    c[2] = static_cast<float>(b << 3 | b >> 2);
}

// The nearest of the four colours for each point; how far off they are together.
float choose(const unsigned* points, unsigned one, unsigned two, unsigned& places)
{
    float colours[4][3];
    unpacked(one, colours[0]);
    unpacked(two, colours[1]);
    for (int c = 0; c < 3; ++c)
    {
        colours[2][c] = (2.0f * colours[0][c] + colours[1][c]) / 3.0f;
        colours[3][c] = (colours[0][c] + 2.0f * colours[1][c]) / 3.0f;
    }
    float all = 0.0f;
    places = 0;
    for (int i = 0; i < 16; ++i)
    {
        float least = 1e9f;
        unsigned best = 0;
        for (unsigned k = 0; k < 4; ++k)
        {
            float off = 0.0f;
            for (int c = 0; c < 3; ++c)
            {
                const float d = channel(points[i], c) - colours[k][c];
                off += d * d;
            }
            if (off < least)
            {
                least = off;
                best = k;
            }
        }
        all += least;
        places |= best << (2 * i);
    }
    return all;
}

std::vector<unsigned> half(const std::vector<unsigned>& from, int side)
{
    std::vector<unsigned> to((side / 2) * (side / 2));
    for (int y = 0; y < side / 2; ++y)
        for (int x = 0; x < side / 2; ++x)
        {
            const unsigned* const p = &from[2 * y * side + 2 * x];
            const unsigned four[] = { p[0], p[1], p[side], p[side + 1] };
            unsigned sum = 0;
            for (int shift = 0; shift < 24; shift += 8)
            {
                unsigned part = 2;
                for (const unsigned one : four)
                    part += one >> shift & 255u;
                sum |= part / 4 << shift;
            }
            to[y * (side / 2) + x] = sum;
        }
    return to;
}

} // anonymous namespace

Plan planFor(float world, int height)
{
    Plan plan;
    plan.world = world;
    plan.side = world <= 512.0f ? 2048 : world < 4096.0f ? 4096 : 8192;
    plan.tile = height >= 1024 ? 1024 : height >= 512 ? 512 : 0;
    return plan;
}

Square squareOf(const Plan& plan, int number)
{
    Square square;
    const int across = (std::max)(1, plan.across());
    square.row = number / across;
    square.column = square.row % 2 ? across - 1 - number % across : number % across;
    square.edge = plan.world / across;
    square.x = (square.column + 0.5f) * square.edge - plan.world / 2.0f;
    square.z = plan.world / 2.0f - (square.row + 0.5f) * square.edge;
    return square;
}

std::vector<unsigned> straightened(const std::vector<unsigned>& points, int side, const std::vector<float>& shares, int across)
{
    std::vector<unsigned> to(points.size());
    const float middle = side / 2.0f, steps = static_cast<float>(across - 1) / side;
    for (int y = 0; y < side; ++y)
    {
        const float down = (y + 0.5f) * steps;
        const int row = (std::min)(across - 2, static_cast<int>(down));
        for (int x = 0; x < side; ++x)
        {
            const float along = (x + 0.5f) * steps;
            const int column = (std::min)(across - 2, static_cast<int>(along));
            const float* const four = &shares[row * across + column];
            const float right = along - column, below = down - row;
            const float share = (four[0] * (1.0f - right) + four[1] * right) * (1.0f - below)
                              + (four[across] * (1.0f - right) + four[across + 1] * right) * below;
            // Between the middles of four points of the picture.
            const float fromX = (std::max)(0.0f, (std::min)(side - 1.001f, middle + (x + 0.5f - middle) * share - 0.5f));
            const float fromY = (std::max)(0.0f, (std::min)(side - 1.001f, middle + (y + 0.5f - middle) * share - 0.5f));
            const int left = static_cast<int>(fromX), top = static_cast<int>(fromY);
            const unsigned byX = static_cast<unsigned>((fromX - left) * 256.0f), byY = static_cast<unsigned>((fromY - top) * 256.0f);
            const unsigned* const p = &points[top * side + left];
            unsigned sum = 0;
            for (int shift = 0; shift < 24; shift += 8)
            {
                const unsigned upper = (p[0] >> shift & 255u) * (256u - byX) + (p[1] >> shift & 255u) * byX;
                const unsigned lower = (p[side] >> shift & 255u) * (256u - byX) + (p[side + 1] >> shift & 255u) * byX;
                sum |= ((upper * (256u - byY) + lower * byY + 32768u) >> 16) << shift;
            }
            to[y * side + x] = sum;
        }
    }
    return to;
}

void compress(const unsigned* points, unsigned char* block)
{
    // The line through the colours along which they differ most.
    float middle[3] = { 0.0f, 0.0f, 0.0f }, spread[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 3; ++c)
            middle[c] += channel(points[i], c) / 16.0f;
    for (int i = 0; i < 16; ++i)
    {
        const float r = channel(points[i], 0) - middle[0], g = channel(points[i], 1) - middle[1], b = channel(points[i], 2) - middle[2];
        spread[0] += r * r; spread[1] += r * g; spread[2] += r * b;
        spread[3] += g * g; spread[4] += g * b; spread[5] += b * b;
    }
    float way[3] = { 1.0f, 1.0f, 1.0f };
    if (spread[0] >= spread[3] && spread[0] >= spread[5])
        way[0] = spread[0], way[1] = spread[1], way[2] = spread[2];
    else if (spread[3] >= spread[5])
        way[0] = spread[1], way[1] = spread[3], way[2] = spread[4];
    else
        way[0] = spread[2], way[1] = spread[4], way[2] = spread[5];
    for (int turn = 0; turn < 4; ++turn)
    {
        const float x = spread[0] * way[0] + spread[1] * way[1] + spread[2] * way[2];
        const float y = spread[1] * way[0] + spread[3] * way[1] + spread[4] * way[2];
        const float z = spread[2] * way[0] + spread[4] * way[1] + spread[5] * way[2];
        const float most = (std::max)(std::fabs(x), (std::max)(std::fabs(y), std::fabs(z)));
        if (most < 1e-6f)
            break;
        way[0] = x / most; way[1] = y / most; way[2] = z / most;
    }
    const float length = way[0] * way[0] + way[1] * way[1] + way[2] * way[2];
    float low = 0.0f, high = 0.0f;
    if (length > 1e-6f)
        for (int i = 0; i < 16; ++i)
        {
            float along = 0.0f;
            for (int c = 0; c < 3; ++c)
                along += (channel(points[i], c) - middle[c]) * way[c] / length;
            low = (std::min)(low, along);
            high = (std::max)(high, along);
        }
    float ends[2][3];
    for (int c = 0; c < 3; ++c)
    {
        ends[0][c] = middle[c] + way[c] * high;
        ends[1][c] = middle[c] + way[c] * low;
    }
    unsigned one = packed(ends[0]), two = packed(ends[1]), places = 0;
    float off = choose(points, one, two, places);

    // The ends that fit these places best, by least squares.
    if (one != two)
    {
        static const float share[4] = { 1.0f, 0.0f, 2.0f / 3.0f, 1.0f / 3.0f };
        float aa = 0.0f, ab = 0.0f, bb = 0.0f, ax[3] = { 0.0f, 0.0f, 0.0f }, bx[3] = { 0.0f, 0.0f, 0.0f };
        for (int i = 0; i < 16; ++i)
        {
            const float a = share[places >> (2 * i) & 3u], b = 1.0f - a;
            aa += a * a; ab += a * b; bb += b * b;
            for (int c = 0; c < 3; ++c)
            {
                ax[c] += a * channel(points[i], c);
                bx[c] += b * channel(points[i], c);
            }
        }
        const float whole = aa * bb - ab * ab;
        if (std::fabs(whole) > 1e-3f)
        {
            for (int c = 0; c < 3; ++c)
            {
                ends[0][c] = (ax[c] * bb - bx[c] * ab) / whole;
                ends[1][c] = (bx[c] * aa - ax[c] * ab) / whole;
            }
            const unsigned first = packed(ends[0]), second = packed(ends[1]);
            unsigned others = 0;
            const float now = choose(points, first, second, others);
            if (now < off)
            {
                one = first;
                two = second;
                places = others;
                off = now;
            }
        }
    }
    if (one < two)                              // the other order means three colours and nothing
    {
        std::swap(one, two);
        places ^= 0x55555555u;                  // 0 and 1, 2 and 3 change places
    }
    if (one == two)
        places = 0;
    block[0] = static_cast<unsigned char>(one);
    block[1] = static_cast<unsigned char>(one >> 8);
    block[2] = static_cast<unsigned char>(two);
    block[3] = static_cast<unsigned char>(two >> 8);
    for (int i = 0; i < 4; ++i)
        block[4 + i] = static_cast<unsigned char>(places >> (8 * i));
}

File::File(const Plan& plan) : m_plan(plan), m_black(0), m_seen(0)
{
    std::size_t size = kHeader;
    for (int side = plan.side; side > 0; side /= 2)
    {
        m_levels.push_back(size);
        const std::size_t blocks = (std::max)(1, side / 4);
        size += blocks * blocks * 8;
    }
    m_bytes.assign(size, 0);
    m_small.assign(static_cast<std::size_t>(plan.across()) * 4 * plan.across() * 4, 0);

    std::memcpy(&m_bytes[0], "DDS ", 4);
    number(m_bytes, 4, 124);
    number(m_bytes, 8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000);       // caps, height, width, format, sizes, bytes
    number(m_bytes, 12, plan.side);
    number(m_bytes, 16, plan.side);
    number(m_bytes, 20, static_cast<unsigned>(plan.side / 4) * (plan.side / 4) * 8);
    number(m_bytes, 28, static_cast<unsigned>(m_levels.size()));
    number(m_bytes, 76, 32);
    number(m_bytes, 80, 0x4);
    std::memcpy(&m_bytes[84], "DXT1", 4);
    number(m_bytes, 108, 0x8 | 0x1000 | 0x400000);
}

// `side` points at left/top of that size of the picture; whole blocks.
void File::store(int level, int left, int top, int side, const std::vector<unsigned>& points)
{
    const int across = (std::max)(1, (m_plan.side >> level) / 4);
    for (int y = 0; y < side; y += 4)
        for (int x = 0; x < side; x += 4)
        {
            unsigned one[16];
            for (int i = 0; i < 16; ++i)
                one[i] = points[(std::min)(side - 1, y + i / 4) * side + (std::min)(side - 1, x + i % 4)];
            compress(one, &m_bytes[m_levels[level] + (static_cast<std::size_t>((top + y) / 4) * across + (left + x) / 4) * 8]);
        }
}

void File::put(int number, const std::vector<unsigned>& points)
{
    if (!m_plan.tile || points.size() != static_cast<std::size_t>(m_plan.tile) * m_plan.tile)
        return;
    const Square square = squareOf(m_plan, number);
    unsigned long long black = 0;
    for (const unsigned one : points)
        black += (one & 0xFFFFFFu) == 0;
    m_black += black;
    m_seen += points.size();
    std::vector<unsigned> now = points;
    int side = m_plan.tile;
    // There is nothing beside the level, in whatever colour: its outermost points take the one of the ground next to them.
    const int last = side - 1, end = m_plan.across() - 1;
    for (int k = 0; side > 2 * kRim && k < kRim; ++k)
        for (int i = 0; i < side; ++i)
        {
            if (square.row == 0)
                now[k * side + i] = now[kRim * side + i];
            if (square.row == end)
                now[(last - k) * side + i] = now[(last - kRim) * side + i];
        }
    for (int k = 0; side > 2 * kRim && k < kRim; ++k)
        for (int i = 0; i < side; ++i)
        {
            if (square.column == 0)
                now[i * side + k] = now[i * side + kRim];
            if (square.column == end)
                now[i * side + last - k] = now[i * side + last - kRim];
        }
    for (int level = 0; side >= 4; ++level, side /= 2)
    {
        store(level, square.column * side, square.row * side, side, now);
        if (side == 4)
            break;
        now = half(now, side);
    }
    const int row = m_plan.across() * 4;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            m_small[(square.row * 4 + y) * row + square.column * 4 + x] = now[y * 4 + x];
}

const std::vector<unsigned char>& File::finish()
{
    std::vector<unsigned> now = m_small;
    int side = m_plan.across() * 4, level = 0;
    while ((m_plan.side >> level) > side)
        ++level;
    for (; side > 1; )
    {
        now = half(now, side);
        side /= 2;
        store(++level, 0, 0, side, now);
    }
    return m_bytes;
}

double File::blackShare() const { return m_seen ? static_cast<double>(m_black) / static_cast<double>(m_seen) : 1.0; }

} // namespace minimap
} // namespace hfe
} // namespace dice

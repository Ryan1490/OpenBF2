// [CHOSEN, not recovered] See ModernMenuWeaponArt.h. The layout of the file is that of Geom/MeshTemplate.cpp and Geom/BundledMeshTemplate.cpp.
#include "ModernMenuWeaponArt.h"
#include "ModernMenuAtlas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace modernmenu {
namespace {

// What is beyond the end is nothing, and then the file is not a good one.
class Reader
{
public:
    explicit Reader(const std::string& file) : m_file(file) {}

    unsigned int number()
    {
        unsigned int value = 0;
        take(&value, sizeof value);
        return value;
    }
    std::string word()
    {
        const unsigned int length = number();
        const std::size_t from = m_at;
        skip(length);
        return m_good ? m_file.substr(from, length) : std::string();
    }
    void take(void* to, std::size_t size)
    {
        const std::size_t from = m_at;
        skip(size);
        if (m_good)
            std::memcpy(to, m_file.data() + from, size);
    }
    void skip(std::size_t size)
    {
        m_good = m_good && size <= m_file.size() - m_at;
        m_at += m_good ? size : 0;
    }
    std::size_t at() const { return m_at; }
    bool good() const { return m_good; }

private:
    const std::string& m_file;
    std::size_t        m_at = 0;
    bool               m_good = true;
};

float clamped(float value, float least, float most) { return (std::max)(least, (std::min)(most, value)); }

} // anonymous namespace

bool readMesh(const std::string& file, ArtMesh& mesh)
{
    mesh = ArtMesh();
    Reader in(file);
    const unsigned int head = in.number(), version = in.number();
    if (version < 5 || version > 64)
        return false;
    in.skip(13);
    const unsigned int geoms = in.number();
    if (!in.good() || !geoms || geoms > 16)
        return false;
    unsigned int levels = 0;
    for (unsigned int i = 0; i < geoms; ++i)
        levels += (std::min)(in.number(), 64u);
    // Where a vertex has what: a line of D3DVERTEXELEMENT9 each.
    const unsigned int elements = in.number();
    if (!in.good() || !levels || elements > 64)
        return false;
    int place = -1, normal = -1, uv = -1;
    for (unsigned int i = 0; i < elements; ++i)
    {
        unsigned char one[8] = {};
        in.take(one, sizeof one);
        const int offset = one[2] | one[3] << 8;
        if (one[0] != 0 || one[1] != 0)         // the end of the list
            continue;
        if (one[6] == 0 && one[4] == 2)
            place = offset;
        else if (one[6] == 3 && one[4] == 2)
            normal = offset;
        else if (one[6] == 5 && one[7] == 0 && one[4] == 1)
            uv = offset;
    }
    in.number();                                // four: triangles
    const unsigned int stride = in.number(), count = in.number();
    const int most = static_cast<int>(stride);
    if (!in.good() || place < 0 || normal < 0 || uv < 0 || place + 12 > most || normal + 12 > most || uv + 8 > most || stride > 256 || count > 4000000u)
        return false;
    const std::size_t vertices = in.at();
    in.skip(static_cast<std::size_t>(stride) * count);
    const unsigned int indices = in.number();
    const std::size_t numbers = in.at();
    in.skip(static_cast<std::size_t>(indices) * 2);
    in.skip(4);
    in.skip(levels * static_cast<std::size_t>((head || version >= 10 ? 24 : 36) + 4));          // the boxes, and how many parts each has
    if (!in.good())
        return false;

    const unsigned int materials = in.number();                 // of the first level of the first mesh
    if (!in.good() || !materials || materials > 256)
        return false;
    std::vector<int> known(count, -1);          // the vertices that are wanted
    for (unsigned int i = 0; i < materials; ++i)
    {
        const unsigned int kind = in.number();
        in.word();                              // the shader
        in.word();                              // how it is drawn
        const unsigned int maps = in.number();
        ArtMesh::Piece piece;
        piece.holes = kind == 2;
        for (unsigned int k = 0; k < maps && in.good(); ++k)
        {
            const std::string name = in.word();
            if (k == 0)
                piece.texture = name;
        }
        const unsigned int firstVertex = in.number(), firstIndex = in.number(), several = in.number();
        in.number();
        in.skip(8);
        if (!in.good())
            return false;
        if (kind == 1 || firstIndex > indices || several > indices - firstIndex)
            continue;
        for (unsigned int k = 0; k + 2 < several; k += 3)
        {
            unsigned int three[3];
            bool there = true;
            for (int c = 0; c < 3; ++c)
            {
                const std::size_t at = numbers + 2 * (static_cast<std::size_t>(firstIndex) + k + c);
                three[c] = firstVertex + (static_cast<unsigned char>(file[at]) | static_cast<unsigned char>(file[at + 1]) << 8);
                there = there && three[c] < count;
            }
            if (!there || three[0] == three[1] || three[1] == three[2] || three[0] == three[2])
                continue;
            for (const unsigned int one : three)
            {
                if (known[one] < 0)
                {
                    const char* const from = file.data() + vertices + static_cast<std::size_t>(stride) * one;
                    ArtMesh::Corner corner;
                    std::memcpy(corner.place, from + place, 12);
                    std::memcpy(corner.normal, from + normal, 12);
                    std::memcpy(corner.uv, from + uv, 8);
                    known[one] = static_cast<int>(mesh.corners.size());
                    mesh.corners.push_back(corner);
                }
                piece.corners.push_back(static_cast<unsigned int>(known[one]));
            }
        }
        if (!piece.corners.empty())
            mesh.pieces.push_back(piece);
    }
    return !mesh.pieces.empty();
}

bool readPaint(const std::string& dds, int most, ArtPaint& paint)
{
    paint = ArtPaint();
    const auto number = [&dds](std::size_t at) {
        unsigned int value = 0;
        for (int i = 3; i >= 0; --i)
            value = value << 8 | static_cast<unsigned char>(dds[at + i]);
        return value;
    };
    if (dds.size() < 128 || dds.compare(0, 4, "DDS ") != 0)
        return false;
    unsigned int high = number(12), wide = number(16);
    const unsigned int mips = (std::max)(1u, number(28));
    const bool packed = (number(80) & 4) != 0;
    const int kind = !packed ? 0 : dds.compare(84, 4, "DXT1") == 0 ? 1 : dds.compare(84, 4, "DXT3") == 0 ? 3 : dds.compare(84, 4, "DXT5") == 0 ? 5 : -1;
    if (kind < 0 || !wide || !high || wide > 16384 || high > 16384 || (!packed && (number(88) != 32 || number(92) != 0x00FF0000u)))
        return false;
    const auto sizeOf = [kind](unsigned int w, unsigned int h) {
        return kind ? static_cast<std::size_t>((w + 3) / 4) * ((h + 3) / 4) * (kind == 1 ? 8 : 16) : static_cast<std::size_t>(w) * h * 4;
    };
    std::size_t at = 128;
    for (unsigned int mip = 1; mip < mips && static_cast<int>((std::max)(wide, high)) > most; ++mip)
    {
        at += sizeOf(wide, high);
        wide = (std::max)(1u, wide / 2);
        high = (std::max)(1u, high / 2);
    }
    if (dds.size() < at + sizeOf(wide, high))
        return false;
    paint.wide = static_cast<int>(wide);
    paint.high = static_cast<int>(high);
    paint.dots.resize(static_cast<std::size_t>(wide) * high * 4);
    const unsigned char* from = reinterpret_cast<const unsigned char*>(dds.data()) + at;
    if (!kind)
    {
        std::memcpy(&paint.dots[0], from, paint.dots.size());
        if (number(104) == 0)                   // it has no alpha
            for (std::size_t i = 3; i < paint.dots.size(); i += 4)
                paint.dots[i] = 255;
        return true;
    }
    for (unsigned int y = 0; y < high; y += 4)
        for (unsigned int x = 0; x < wide; x += 4)
        {
            unsigned char block[64];
            unpackBlock(from, kind, block);
            from += kind == 1 ? 8 : 16;
            for (unsigned int row = 0; row < 4 && y + row < high; ++row)
                for (unsigned int column = 0; column < 4 && x + column < wide; ++column)
                    std::memcpy(&paint.dots[4 * (static_cast<std::size_t>(y + row) * wide + x + column)], block + 4 * (4 * row + column), 4);
        }
    return true;
}

namespace {

// How much of each of so many parts of a picture the thing on it covers, from edge to edge of that thing. Empty: there is nothing on it, or no edge can be told.
const int kAcross = 48, kDown = 14;
std::vector<float> outlineOf(const unsigned char* dots, int wide, int high)
{
    int x0 = wide, x1 = -1, y0 = high, y1 = -1;
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x)
            if (dots[4 * (static_cast<std::size_t>(y) * wide + x) + 3] > 90)
            {
                x0 = (std::min)(x0, x), x1 = (std::max)(x1, x);
                y0 = (std::min)(y0, y), y1 = (std::max)(y1, y);
            }
    if (x1 - x0 < 8 || y1 - y0 < 3)
        return std::vector<float>();
    std::vector<float> parts(kAcross * kDown), seen(kAcross * kDown);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            const std::size_t part = static_cast<std::size_t>((y - y0) * kDown / (y1 - y0 + 1)) * kAcross + (x - x0) * kAcross / (x1 - x0 + 1);
            parts[part] += dots[4 * (static_cast<std::size_t>(y) * wide + x) + 3] > 90 ? 1.0f : 0.0f;
            seen[part] += 1.0f;
        }
    float all = 0.0f;
    for (std::size_t i = 0; i < parts.size(); ++i)
        all += parts[i] = seen[i] > 0.0f ? parts[i] / seen[i] : 0.0f;
    return all > 0.95f * parts.size() ? std::vector<float>() : parts;           // it fills all of it: a picture with a ground, and no outline
}

} // anonymous namespace

bool readPicture(const std::string& file, ArtPaint& paint)
{
    if (file.compare(0, 4, "DDS ") == 0)
        return readPaint(file, 1024, paint);
    paint = ArtPaint();
    const auto at = [&file](std::size_t i) { return static_cast<unsigned int>(static_cast<unsigned char>(file[i])); };
    if (file.size() < 18 || at(1) != 0 || (at(2) != 2 && at(2) != 10) || (at(16) != 24 && at(16) != 32))
        return false;
    const unsigned int wide = at(12) | at(13) << 8, high = at(14) | at(15) << 8, each = at(16) / 8;
    if (!wide || !high || wide > 4096 || high > 4096)
        return false;
    paint.dots.assign(static_cast<std::size_t>(wide) * high * 4, 255);
    std::size_t from = 18 + at(0), dot = 0;
    const std::size_t dots = static_cast<std::size_t>(wide) * high;
    const auto put = [&](std::size_t source) {
        const std::size_t row = dot / wide, to = 4 * ((at(17) & 0x20 ? row : high - 1 - row) * wide + dot % wide);       // most begin with the lowest line
        for (unsigned int i = 0; i < each; ++i)
            paint.dots[to + i] = static_cast<unsigned char>(file[source + i]);
        ++dot;
    };
    while (dot < dots)
    {
        unsigned int several = 1;
        bool same = false;
        if (at(2) == 10)                        // so many alike, or so many one after the other
        {
            if (from >= file.size())
                break;
            same = (at(from) & 0x80) != 0;
            several = (at(from++) & 0x7F) + 1;
        }
        if (from + (same ? 1 : several) * static_cast<std::size_t>(each) > file.size())
            break;
        for (unsigned int i = 0; i < several && dot < dots; ++i)
            put(from + (same ? 0 : i * static_cast<std::size_t>(each)));
        from += (same ? 1 : several) * static_cast<std::size_t>(each);
    }
    if (dot < dots)
    {
        paint = ArtPaint();
        return false;
    }
    paint.wide = static_cast<int>(wide);
    paint.high = static_cast<int>(high);
    return true;
}

bool looksRight(const ArtMesh& mesh, const ArtPaint& picture)
{
    if (picture.dots.empty())
        return false;
    const std::vector<float> shown = outlineOf(&picture.dots[0], picture.wide, picture.high);
    const std::string drawn = shown.empty() ? std::string() : drawSide(mesh, std::vector<const ArtPaint*>(), 192, 72);
    const std::vector<float> own = drawn.empty() ? std::vector<float>() : outlineOf(reinterpret_cast<const unsigned char*>(drawn.data()) + 18, 192, 72);
    if (own.empty())
        return false;
    float right = 0.0f, left = 0.0f;            // how much differs
    for (int y = 0; y < kDown; ++y)
        for (int x = 0; x < kAcross; ++x)
        {
            right += std::fabs(shown[y * kAcross + x] - own[y * kAcross + x]);
            left += std::fabs(shown[y * kAcross + x] - own[y * kAcross + kAcross - 1 - x]);
        }
    return right < 0.75f * left;                // the magazine of a mesh may hang far below it, or its stock be folded
}

std::string drawSide(const ArtMesh& mesh, const std::vector<const ArtPaint*>& paints, int wide, int high, bool left)
{
    const float side = left ? -1.0f : 1.0f;
    if (wide < 8 || high < 8 || wide > 4096 || high > 4096)
        return std::string();
    float least[2] = { 1.0e9f, 1.0e9f }, most[2] = { -1.0e9f, -1.0e9f };        // ahead and up
    for (const ArtMesh::Piece& piece : mesh.pieces)
        for (const unsigned int one : piece.corners)
            for (int i = 0; i < 2; ++i)
            {
                const float at = mesh.corners[one].place[i ? 1 : 2];
                least[i] = (std::min)(least[i], at);
                most[i] = (std::max)(most[i], at);
            }
    if (!(most[0] > least[0]) || !(most[1] > least[1]))
        return std::string();
    const int fine = 3, across = wide * fine, down = high * fine;               // each dot is the middle of nine
    const float scale = fine * (std::min)(0.97f * wide / (most[0] - least[0]), 0.94f * high / (most[1] - least[1]));
    const float begin = 0.5f * (across - side * (least[0] + most[0]) * scale), top = 0.5f * (down + (least[1] + most[1]) * scale);
    std::vector<float> near_(static_cast<std::size_t>(across) * down, -1.0e9f);
    std::vector<unsigned char> dots(static_cast<std::size_t>(across) * down * 3);

    // From over his shoulder, and a little from ahead.
    const float light[3] = { side * 0.50f, 0.80f, 0.33f }, between[3] = { side * 0.866f, 0.462f, 0.191f };
    for (std::size_t i = 0; i < mesh.pieces.size(); ++i)
    {
        const ArtMesh::Piece& piece = mesh.pieces[i];
        const ArtPaint* const paint = i < paints.size() && paints[i] && !paints[i]->dots.empty() ? paints[i] : 0;
        for (std::size_t k = 0; k + 2 < piece.corners.size(); k += 3)
        {
            const ArtMesh::Corner* const corner[3] = { &mesh.corners[piece.corners[k]], &mesh.corners[piece.corners[k + 1]], &mesh.corners[piece.corners[k + 2]] };
            float x[3], y[3];
            for (int c = 0; c < 3; ++c)
            {
                x[c] = begin + side * corner[c]->place[2] * scale;
                y[c] = top - corner[c]->place[1] * scale;
            }
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (std::fabs(area) < 1.0e-6f)
                continue;
            const int x0 = (std::max)(0, static_cast<int>(std::floor((std::min)((std::min)(x[0], x[1]), x[2])))), x1 = (std::min)(across - 1, static_cast<int>(std::ceil((std::max)((std::max)(x[0], x[1]), x[2]))));
            const int y0 = (std::max)(0, static_cast<int>(std::floor((std::min)((std::min)(y[0], y[1]), y[2])))), y1 = (std::min)(down - 1, static_cast<int>(std::ceil((std::max)((std::max)(y[0], y[1]), y[2]))));
            for (int py = y0; py <= y1; ++py)
                for (int px = x0; px <= x1; ++px)
                {
                    const float fx = px + 0.5f, fy = py + 0.5f;
                    float part[3];
                    part[1] = ((fx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (fy - y[0])) / area;
                    part[2] = ((x[1] - x[0]) * (fy - y[0]) - (fx - x[0]) * (y[1] - y[0])) / area;
                    part[0] = 1.0f - part[1] - part[2];
                    if (part[0] < 0.0f || part[1] < 0.0f || part[2] < 0.0f)
                        continue;
                    const std::size_t dot = static_cast<std::size_t>(py) * across + px;
                    float depth = 0.0f, uv[2] = { 0.0f, 0.0f }, normal[3] = { 0.0f, 0.0f, 0.0f };
                    for (int c = 0; c < 3; ++c)
                        depth += part[c] * side * corner[c]->place[0];
                    if (depth <= near_[dot])
                        continue;
                    for (int c = 0; c < 3; ++c)
                    {
                        for (int n = 0; n < 2; ++n)
                            uv[n] += part[c] * corner[c]->uv[n];
                        for (int n = 0; n < 3; ++n)
                            normal[n] += part[c] * corner[c]->normal[n];
                    }
                    float colour[4] = { 128.0f, 128.0f, 128.0f, 60.0f };
                    if (paint)
                    {
                        const int u = (std::min)(paint->wide - 1, static_cast<int>((uv[0] - std::floor(uv[0])) * paint->wide));
                        const int v = (std::min)(paint->high - 1, static_cast<int>((uv[1] - std::floor(uv[1])) * paint->high));
                        const unsigned char* const from = &paint->dots[4 * (static_cast<std::size_t>(v) * paint->wide + u)];
                        if (piece.holes && from[3] < 128)
                            continue;
                        for (int n = 0; n < 4; ++n)
                            colour[n] = from[n];
                    }
                    near_[dot] = depth;
                    const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
                    const float turned = (length > 1.0e-6f ? 1.0f / length : 0.0f) * (side * normal[0] < 0.0f ? -1.0f : 1.0f);  // the inside of a thing that is open
                    float lit = 0.0f, shine = 0.0f;
                    for (int n = 0; n < 3; ++n)
                    {
                        lit += normal[n] * turned * light[n];
                        shine += normal[n] * turned * between[n];
                    }
                    const float bright = 0.55f + 0.95f * (std::max)(0.0f, lit);
                    const float gloss = piece.holes ? 0.0f : 0.22f * colour[3] * std::pow((std::max)(0.0f, shine), 18.0f);
                    for (int n = 0; n < 3; ++n)
                        dots[3 * dot + n] = static_cast<unsigned char>(clamped(colour[n] * bright + gloss, 0.0f, 255.0f));
                }
        }
    }

    std::string tga(18 + static_cast<std::size_t>(wide) * high * 4, '\0');
    tga[2] = 2;
    tga[12] = static_cast<char>(wide & 255);
    tga[13] = static_cast<char>(wide >> 8);
    tga[14] = static_cast<char>(high & 255);
    tga[15] = static_cast<char>(high >> 8);
    tga[16] = 32;
    tga[17] = 0x28;                             // eight bits of alpha, the upper line first
    for (int row = 0; row < high; ++row)
        for (int column = 0; column < wide; ++column)
        {
            int there = 0, sum[3] = { 0, 0, 0 };
            for (int i = 0; i < fine * fine; ++i)
            {
                const std::size_t dot = static_cast<std::size_t>(row * fine + i / fine) * across + column * fine + i % fine;
                if (near_[dot] <= -1.0e9f)
                    continue;
                ++there;
                for (int n = 0; n < 3; ++n)
                    sum[n] += dots[3 * dot + n];
            }
            if (!there)
                continue;
            char* const to = &tga[18 + 4 * (static_cast<std::size_t>(row) * wide + column)];
            for (int n = 0; n < 3; ++n)
                to[n] = static_cast<char>(sum[n] / there);
            to[3] = static_cast<char>(255 * there / (fine * fine));
        }
    return tga;
}

} // namespace modernmenu

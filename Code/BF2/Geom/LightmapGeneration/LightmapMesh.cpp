// [CHOSEN, not recovered] See LightmapMesh.h.

// The editor's RendDX9 flavour and the stand-alone check are its only images.
#if (defined(BF2_IMAGE_RENDDX9) && defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR) || defined(BF2_LIGHTMAP_CHECK)

#include "LightmapMesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {

namespace {

// A bounds-checked little-endian reader; a read past the end clears `ok` and answers zeroes.
struct Bytes
{
    Bytes(const unsigned char* bytes, size_t count) : data(bytes), size(count), at(0), ok(true) {}

    const unsigned char* take(size_t count)
    {
        if (!ok || count > size - at)
        {
            ok = false;
            return 0;
        }
        const unsigned char* const result = data + at;
        at += count;
        return result;
    }
    unsigned int u32()
    {
        unsigned int value = 0;
        if (const unsigned char* const p = take(4))
            std::memcpy(&value, p, 4);
        return value;
    }
    unsigned short u16()
    {
        unsigned short value = 0;
        if (const unsigned char* const p = take(2))
            std::memcpy(&value, p, 2);
        return value;
    }
    std::string text()
    {
        const unsigned int length = u32();
        const unsigned char* const p = take(length);
        return p ? std::string(reinterpret_cast<const char*>(p), length) : std::string();
    }

    const unsigned char* data;
    size_t               size;
    size_t               at;
    bool                 ok;
};

const unsigned int kUsagePosition    = 0;       // D3DDECLUSAGE in the low byte, its index in the high one
const unsigned int kUsageNormal      = 3;
const unsigned int kUsageBaseUv      = 5;
const unsigned int kNoAttribute      = 0xFFFFFFFFu;

// The alpha of the four-by-four block at `block`, into `out` (16 bytes).
void decodeBlockAlpha(const unsigned char* block, unsigned int format, unsigned char* out)
{
    if (format == '1')
    {
        const unsigned int first = block[0] | (block[1] << 8);
        const unsigned int second = block[2] | (block[3] << 8);
        for (int i = 0; i < 16; ++i)
        {
            const unsigned int index = (block[4 + i / 4] >> (2 * (i % 4))) & 3u;
            out[i] = first <= second && index == 3u ? 0 : 255;
        }
    }
    else if (format == '3')
    {
        for (int i = 0; i < 16; ++i)
            out[i] = static_cast<unsigned char>(((block[i / 2] >> (4 * (i % 2))) & 15u) * 17u);
    }
    else
    {
        unsigned int ramp[8] = { block[0], block[1], 0, 0, 0, 0, 0, 255 };
        if (ramp[0] > ramp[1])
            for (unsigned int k = 1; k < 7; ++k)
                ramp[k + 1] = ((7 - k) * ramp[0] + k * ramp[1]) / 7;
        else
            for (unsigned int k = 1; k < 5; ++k)
                ramp[k + 1] = ((5 - k) * ramp[0] + k * ramp[1]) / 5;
        unsigned long long bits = 0;
        for (int i = 0; i < 6; ++i)
            bits |= static_cast<unsigned long long>(block[2 + i]) << (8 * i);
        for (int i = 0; i < 16; ++i)
            out[i] = static_cast<unsigned char>(ramp[(bits >> (3 * i)) & 7u]);
    }
}

inline float clamped(float value) { return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value; }

// The point of the segment a-b nearest to p: its place along it, and the squared distance.
inline float nearestOnEdge(const float* a, const float* b, float px, float py, float& along)
{
    const float dx = b[0] - a[0], dy = b[1] - a[1];
    const float length = dx * dx + dy * dy;
    along = length > 0.0f ? clamped(((px - a[0]) * dx + (py - a[1]) * dy) / length) : 0.0f;
    const float ex = a[0] + along * dx - px, ey = a[1] + along * dy - py;
    return ex * ex + ey * ey;
}

} // anonymous namespace


// The layout Geom/MeshTemplate.cpp and StaticMeshTemplate.cpp read: header, geoms and lod counts, vertex
// attributes, vertices, indices, then per lod the bounds and nodes, then per lod the materials.
bool readStaticMeshFile(const unsigned char* data, size_t size, LightmapMesh& mesh, std::string& error)
{
    mesh = LightmapMesh();
    Bytes in(data, size);
    const unsigned int head = in.u32();
    const unsigned int version = in.u32();
    in.take(13);
    const unsigned int geomCount = in.u32();
    if (!in.ok || geomCount > 64)
    {
        error = "not a static mesh";
        return false;
    }
    std::vector<unsigned int> lodCounts(geomCount);
    for (unsigned int g = 0; g < geomCount; ++g)
    {
        lodCounts[g] = in.u32();
        if (lodCounts[g] > 64)
        {
            error = "not a static mesh";
            return false;
        }
    }

    unsigned int position = kNoAttribute, normal = kNoAttribute, baseUv = kNoAttribute, lightmapUv = kNoAttribute;
    unsigned int lastUvSet = 0;
    const unsigned int attributeCount = in.u32();
    for (unsigned int i = 0; i < attributeCount && in.ok; ++i)
    {
        const unsigned int flag = in.u16();
        const unsigned int offset = in.u16();
        in.u16();
        const unsigned int usage = in.u16();
        if (flag == 255)
            continue;
        if (usage == kUsagePosition)
            position = offset;
        else if (usage == kUsageNormal)
            normal = offset;
        else if (usage == kUsageBaseUv)
            baseUv = offset;
        else if ((usage & 0xFFu) == kUsageBaseUv && (usage >> 8) > lastUvSet)
        {
            lastUvSet = usage >> 8;                             // the lightmap's is the last (StaticMeshMaterial.cpp)
            lightmapUv = offset;
        }
    }
    const unsigned int primitive = in.u32();
    const unsigned int stride = in.u32();
    const unsigned int vertexCount = in.u32();
    const unsigned char* const vertices = in.take(static_cast<size_t>(stride) * vertexCount);
    const unsigned int indexCount = in.u32();
    const unsigned char* const indices = in.take(2 * static_cast<size_t>(indexCount));
    in.u32();
    if (!in.ok || primitive != 4 || position == kNoAttribute || position + 12 > stride
        || (normal != kNoAttribute && normal + 12 > stride) || (baseUv != kNoAttribute && baseUv + 8 > stride)
        || (lightmapUv != kNoAttribute && lightmapUv + 8 > stride))
    {
        error = "a static mesh of an unknown vertex layout";
        return false;
    }

    for (unsigned int g = 0; g < geomCount; ++g)
        for (unsigned int l = 0; l < lodCounts[g]; ++l)
        {
            in.take(head != 0 || version >= 10 ? 24 : 36);
            const unsigned int nodes = in.u32();
            in.take(64 * static_cast<size_t>(nodes));
        }
    mesh.lods.resize(geomCount);
    for (unsigned int g = 0; g < geomCount; ++g)
    {
        mesh.lods[g].resize(lodCounts[g]);
        for (unsigned int l = 0; l < lodCounts[g]; ++l)
        {
            const unsigned int materialCount = in.u32();
            for (unsigned int m = 0; m < materialCount && in.ok; ++m)
            {
                LightmapMeshMaterial material;
                material.alphaTested = in.u32() == 2;
                in.text();                                      // the effect
                in.text();                                      // the technique
                const unsigned int mapCount = in.u32();
                for (unsigned int t = 0; t < mapCount && in.ok; ++t)
                {
                    const std::string map = in.text();
                    if (t == 0)
                        material.baseTexture = map;
                }
                const unsigned int vertexStart = in.u32();
                const unsigned int indexStart = in.u32();
                const unsigned int count = in.u32();
                in.u32();
                in.take(version >= 11 ? 32 : 8);
                if (!in.ok || indexStart > indexCount || count > indexCount - indexStart)
                {
                    error = "a static mesh with a material outside its indices";
                    return false;
                }
                material.firstIndex = static_cast<unsigned int>(mesh.indices.size());
                material.indexCount = count - count % 3;
                for (unsigned int i = 0; i < material.indexCount; ++i)
                {
                    unsigned short index;
                    std::memcpy(&index, indices + 2 * (static_cast<size_t>(indexStart) + i), 2);
                    if (vertexStart + index >= vertexCount)
                    {
                        error = "a static mesh with an index outside its vertices";
                        return false;
                    }
                    mesh.indices.push_back(vertexStart + index);
                }
                mesh.lods[g][l].push_back(material);
            }
        }
    }
    if (!in.ok)
    {
        error = "a static mesh cut short";
        return false;
    }

    mesh.hasLightmapUvs = lightmapUv != kNoAttribute;
    mesh.vertices.resize(vertexCount);
    for (unsigned int i = 0; i < vertexCount; ++i)
    {
        const unsigned char* const source = vertices + static_cast<size_t>(stride) * i;
        LightmapMeshVertex& vertex = mesh.vertices[i];
        std::memset(&vertex, 0, sizeof(vertex));
        std::memcpy(vertex.position, source + position, 12);
        if (normal != kNoAttribute)
            std::memcpy(vertex.normal, source + normal, 12);
        if (baseUv != kNoAttribute)
            std::memcpy(vertex.uv, source + baseUv, 8);
        if (lightmapUv != kNoAttribute)
            std::memcpy(vertex.lightmapUv, source + lightmapUv, 8);
    }
    return true;
}

bool readTextureAlpha(const unsigned char* data, size_t size, unsigned int maxSize, TracerAlphaTexture& out)
{
    if (size < 128 || std::memcmp(data, "DDS ", 4) != 0)
        return false;
    unsigned int header[32];
    std::memcpy(header, data, sizeof(header));
    unsigned int height = header[3], width = header[4];
    const unsigned int levels = std::max(1u, header[7]);
    const bool compressed = (header[20] & 4u) != 0;
    const unsigned int format = data[87];                       // the last letter of 'DXT1', 'DXT3', 'DXT5'
    if (!width || !height || width > 16384 || height > 16384
        || (compressed ? std::memcmp(data + 84, "DXT", 3) != 0 || (format != '1' && format != '3' && format != '5')
                       : header[22] != 32 || header[26] != 0xFF000000u))
        return false;
    const size_t unit = !compressed ? 4 : format == '1' ? 8 : 16;
    size_t at = 128;
    for (unsigned int level = 0; ; ++level)
    {
        const size_t columns = compressed ? (width + 3) / 4 : width;
        const size_t rows = compressed ? (height + 3) / 4 : height;
        const size_t bytes = columns * rows * unit;
        if (bytes > size - at)
            return false;
        if ((width <= maxSize && height <= maxSize) || level + 1 == levels)
        {
            out.width = width;
            out.height = height;
            out.alpha.assign(static_cast<size_t>(width) * height, 255);
            if (!compressed)
            {
                for (size_t i = 0; i < out.alpha.size(); ++i)
                    out.alpha[i] = data[at + 4 * i + 3];
                return true;
            }
            for (size_t row = 0; row < rows; ++row)
                for (size_t column = 0; column < columns; ++column)
                {
                    unsigned char block[16];
                    decodeBlockAlpha(data + at + (row * columns + column) * unit, format, block);
                    for (size_t y = 0; y < 4 && 4 * row + y < height; ++y)
                        for (size_t x = 0; x < 4 && 4 * column + x < width; ++x)
                            out.alpha[(4 * row + y) * width + 4 * column + x] = block[4 * y + x];
                }
            return true;
        }
        at += bytes;
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
    }
}

bool readSampleFile(const unsigned char* data, size_t size, LightmapSampleGrid& grid)
{
    Bytes in(data, size);
    const bool tagged = size >= 4 && (std::memcmp(data, "SMP1", 4) == 0 || std::memcmp(data, "SMP2", 4) == 0);
    if (tagged)
        in.take(4);
    grid.width = in.u32();
    grid.height = in.u32();
    if (!in.ok || !grid.width || !grid.height || grid.width > 8192 || grid.height > 8192)
        return false;
    const size_t count = static_cast<size_t>(grid.width) * grid.height;
    const size_t stride = tagged ? 28 : 24;                     // the triangle number is not needed here
    const unsigned char* const texels = in.take(count * stride);
    if (!texels)
        return false;
    grid.texels.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        LightmapTexelSample& texel = grid.texels[i];
        std::memcpy(&texel, texels + i * stride, 24);
        // A NaN marks an empty texel, and so does a position within FLT_EPSILON of the origin.
        bool present = false;
        for (int k = 0; k < 3; ++k)
            present = present || std::fabs(texel.position[k]) > 1.1920929e-7f;
        if (!present || texel.position[0] != texel.position[0] || texel.position[1] != texel.position[1]
            || texel.position[2] != texel.position[2])
            std::memset(&texel, 0, sizeof(texel));
    }
    return true;
}

void makeSampleGrid(const LightmapMesh& mesh, unsigned int geom, unsigned int lod, unsigned int width,
                    unsigned int height, LightmapSampleGrid& grid)
{
    grid.width = width;
    grid.height = height;
    LightmapTexelSample empty;
    std::memset(&empty, 0, sizeof(empty));
    grid.texels.assign(static_cast<size_t>(width) * height, empty);
    if (!mesh.hasLightmapUvs || geom >= mesh.lods.size() || lod >= mesh.lods[geom].size())
        return;
    // The squared distance, in texels, from the texel's centre to the surface it took: 0 inside a triangle.
    // Half a texel away, less the rounding of an edge lying on the border between two texels, is out of reach.
    std::vector<float> distance(grid.texels.size(), 0.24f);
    const std::vector<LightmapMeshMaterial>& materials = mesh.lods[geom][lod];
    for (size_t m = 0; m < materials.size(); ++m)
    {
        for (unsigned int i = 0; i + 2 < materials[m].indexCount; i += 3)
        {
            const LightmapMeshVertex* corner[3];
            float p[3][2];
            float low[2] = { 1.0e9f, 1.0e9f }, high[2] = { -1.0e9f, -1.0e9f };
            for (int k = 0; k < 3; ++k)
            {
                corner[k] = &mesh.vertices[mesh.indices[materials[m].firstIndex + i + k]];
                p[k][0] = corner[k]->lightmapUv[0] * static_cast<float>(width) - 0.5f;
                p[k][1] = corner[k]->lightmapUv[1] * static_cast<float>(height) - 0.5f;
                for (int a = 0; a < 2; ++a)
                {
                    low[a] = std::min(low[a], p[k][a]);
                    high[a] = std::max(high[a], p[k][a]);
                }
            }
            if (!(low[0] > -1.0e6f && low[1] > -1.0e6f && high[0] < 1.0e6f && high[1] < 1.0e6f))
                continue;
            const int x0 = std::max(0, static_cast<int>(std::ceil(low[0] - 0.5f)));
            const int y0 = std::max(0, static_cast<int>(std::ceil(low[1] - 0.5f)));
            const int x1 = std::min(static_cast<int>(width) - 1, static_cast<int>(std::floor(high[0] + 0.5f)));
            const int y1 = std::min(static_cast<int>(height) - 1, static_cast<int>(std::floor(high[1] + 0.5f)));
            const float area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const size_t at = static_cast<size_t>(y) * width + x;
                    if (distance[at] == 0.0f)
                        continue;
                    const float px = static_cast<float>(x), py = static_cast<float>(y);
                    float w[3] = { -1.0f, -1.0f, -1.0f };
                    if (std::fabs(area) > 1.0e-12f)
                    {
                        w[1] = ((px - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (py - p[0][1])) / area;
                        w[2] = ((p[1][0] - p[0][0]) * (py - p[0][1]) - (px - p[0][0]) * (p[1][1] - p[0][1])) / area;
                        w[0] = 1.0f - w[1] - w[2];
                    }
                    float d = 0.0f;
                    if (!(w[0] >= 0.0f && w[1] >= 0.0f && w[2] >= 0.0f))
                    {
                        d = 1.0e9f;
                        for (int e = 0; e < 3; ++e)
                        {
                            float along;
                            const float edge = nearestOnEdge(p[e], p[(e + 1) % 3], px, py, along);
                            if (edge < d)
                            {
                                d = edge;
                                w[e] = 1.0f - along;
                                w[(e + 1) % 3] = along;
                                w[(e + 2) % 3] = 0.0f;
                            }
                        }
                        d = std::max(d, 1.0e-12f);
                    }
                    if (d >= distance[at])
                        continue;
                    distance[at] = d;
                    LightmapTexelSample& texel = grid.texels[at];
                    for (int k = 0; k < 3; ++k)
                    {
                        texel.position[k] = w[0] * corner[0]->position[k] + w[1] * corner[1]->position[k]
                                          + w[2] * corner[2]->position[k];
                        texel.normal[k] = w[0] * corner[0]->normal[k] + w[1] * corner[1]->normal[k]
                                        + w[2] * corner[2]->normal[k];
                    }
                    const float length = std::sqrt(texel.normal[0] * texel.normal[0] + texel.normal[1] * texel.normal[1]
                                                   + texel.normal[2] * texel.normal[2]);
                    for (int k = 0; k < 3 && length > 0.0f; ++k)
                        texel.normal[k] /= length;
                    if (!lightmapTexelPresent(texel))
                        texel.position[1] = 1.0e-6f;            // the object's very origin is a surface too
                }
        }
    }
}

bool lightmapUvsApart(const LightmapMesh& mesh, unsigned int geom, unsigned int lod)
{
    if (!mesh.hasLightmapUvs || geom >= mesh.lods.size() || lod >= mesh.lods[geom].size())
        return false;
    const int kSide = 256;
    const float kMargin = 0.01f;                                // DICE's own reach a little past the border
    std::vector<unsigned char> covered(static_cast<size_t>(kSide) * kSide, 0);
    size_t triangles = 0, outside = 0, flat = 0, taken = 0, again = 0;
    const std::vector<LightmapMeshMaterial>& materials = mesh.lods[geom][lod];
    for (size_t m = 0; m < materials.size(); ++m)
        for (unsigned int i = 0; i + 2 < materials[m].indexCount; i += 3)
        {
            ++triangles;
            const float* p[3];
            float low[2] = { 1.0e9f, 1.0e9f }, high[2] = { -1.0e9f, -1.0e9f };
            for (int k = 0; k < 3; ++k)
            {
                p[k] = mesh.vertices[mesh.indices[materials[m].firstIndex + i + k]].lightmapUv;
                for (int a = 0; a < 2; ++a)
                {
                    low[a] = std::min(low[a], p[k][a]);
                    high[a] = std::max(high[a], p[k][a]);
                }
            }
            // Written so that a NaN counts as outside.
            if (!(low[0] >= -kMargin && low[1] >= -kMargin && high[0] <= 1.0f + kMargin && high[1] <= 1.0f + kMargin))
            {
                ++outside;
                continue;
            }
            const double area = static_cast<double>(p[1][0] - p[0][0]) * static_cast<double>(p[2][1] - p[0][1])
                              - static_cast<double>(p[2][0] - p[0][0]) * static_cast<double>(p[1][1] - p[0][1]);
            if (std::fabs(area) < 1.0e-9)
            {
                ++flat;
                continue;
            }
            const float size = static_cast<float>(kSide);
            const int x0 = std::max(0, static_cast<int>(std::floor(low[0] * size - 0.5f)));
            const int y0 = std::max(0, static_cast<int>(std::floor(low[1] * size - 0.5f)));
            const int x1 = std::min(kSide - 1, static_cast<int>(std::ceil(high[0] * size)));
            const int y1 = std::min(kSide - 1, static_cast<int>(std::ceil(high[1] * size)));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const double px = (x + 0.5) / kSide, py = (y + 0.5) / kSide;
                    const double w0 = ((p[1][0] - px) * (p[2][1] - py) - (p[2][0] - px) * (p[1][1] - py)) / area;
                    const double w1 = ((p[2][0] - px) * (p[0][1] - py) - (p[0][0] - px) * (p[2][1] - py)) / area;
                    if (!(w0 > 1.0e-4 && w1 > 1.0e-4 && 1.0 - w0 - w1 > 1.0e-4))
                        continue;                               // an edge two faces share is nobody's
                    unsigned char& texel = covered[static_cast<size_t>(y) * kSide + x];
                    ++taken;
                    again += texel;
                    texel = 1;
                }
        }
    return triangles && outside * 5 <= triangles && flat * 2 <= triangles && again * 5 <= taken;
}

void makeSurfaceSamples(const LightmapMesh& mesh, unsigned int geom, unsigned int lod, unsigned int side,
                        LightmapSampleGrid& grid)
{
    grid.width = grid.height = side;
    LightmapTexelSample empty;
    std::memset(&empty, 0, sizeof(empty));
    grid.texels.assign(static_cast<size_t>(side) * side, empty);
    if (geom >= mesh.lods.size() || lod >= mesh.lods[geom].size())
        return;
    // Each triangle's end on a line as long as the whole surface; the samples stand on it at equal steps.
    std::vector<const LightmapMeshVertex*> corners;
    std::vector<double> ends;
    double total = 0.0;
    const std::vector<LightmapMeshMaterial>& materials = mesh.lods[geom][lod];
    for (size_t m = 0; m < materials.size(); ++m)
        for (unsigned int i = 0; i + 2 < materials[m].indexCount; i += 3)
        {
            const LightmapMeshVertex* corner[3];
            for (int k = 0; k < 3; ++k)
                corner[k] = &mesh.vertices[mesh.indices[materials[m].firstIndex + i + k]];
            double a[3], b[3];
            for (int k = 0; k < 3; ++k)
            {
                a[k] = static_cast<double>(corner[1]->position[k]) - corner[0]->position[k];
                b[k] = static_cast<double>(corner[2]->position[k]) - corner[0]->position[k];
            }
            const double c[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            const double area = 0.5 * std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
            if (!(area > 0.0 && area < 1.0e12))
                continue;
            total += area;
            ends.push_back(total);
            corners.insert(corners.end(), corner, corner + 3);
        }
    if (ends.empty())
        return;
    size_t at = 0;
    for (size_t i = 0; i < grid.texels.size(); ++i)
    {
        const double along = (static_cast<double>(i) + 0.5) / static_cast<double>(grid.texels.size()) * total;
        while (at + 1 < ends.size() && ends[at] < along)
            ++at;
        // The place on the triangle: the plane's most even sequence (M. Roberts' R2), its far half folded back.
        double u = std::fmod(0.7548776662466927 * static_cast<double>(i) + 0.5, 1.0);
        double v = std::fmod(0.5698402909980532 * static_cast<double>(i) + 0.5, 1.0);
        if (u + v > 1.0)
        {
            u = 1.0 - u;
            v = 1.0 - v;
        }
        const float w[3] = { static_cast<float>(1.0 - u - v), static_cast<float>(u), static_cast<float>(v) };
        const LightmapMeshVertex* const* const corner = &corners[3 * at];
        LightmapTexelSample& texel = grid.texels[i];
        for (int k = 0; k < 3; ++k)
        {
            texel.position[k] = w[0] * corner[0]->position[k] + w[1] * corner[1]->position[k] + w[2] * corner[2]->position[k];
            texel.normal[k] = w[0] * corner[0]->normal[k] + w[1] * corner[1]->normal[k] + w[2] * corner[2]->normal[k];
        }
        const float length = std::sqrt(texel.normal[0] * texel.normal[0] + texel.normal[1] * texel.normal[1]
                                       + texel.normal[2] * texel.normal[2]);
        for (int k = 0; k < 3 && length > 0.0f; ++k)
            texel.normal[k] /= length;
        if (!lightmapTexelPresent(texel))
            texel.position[1] = 1.0e-6f;                        // the object's very origin is a surface too
    }
}

void halveSampleGrid(LightmapSampleGrid& grid)
{
    const unsigned int width = std::max(1u, grid.width / 2), height = std::max(1u, grid.height / 2);
    for (unsigned int y = 0; y < height; ++y)
        for (unsigned int x = 0; x < width; ++x)
            grid.texels[static_cast<size_t>(y) * width + x] =
                grid.texels[static_cast<size_t>(std::min(2 * y, grid.height - 1)) * grid.width
                            + std::min(2 * x, grid.width - 1)];
    grid.width = width;
    grid.height = height;
    grid.texels.resize(static_cast<size_t>(width) * height);
}

float lightmapMeshArea(const LightmapMesh& mesh, unsigned int geom, unsigned int lod)
{
    float total = 0.0f;
    if (geom >= mesh.lods.size() || lod >= mesh.lods[geom].size())
        return total;
    const std::vector<LightmapMeshMaterial>& materials = mesh.lods[geom][lod];
    for (size_t m = 0; m < materials.size(); ++m)
        for (unsigned int i = 0; i + 2 < materials[m].indexCount; i += 3)
        {
            const float* p[3];
            for (int k = 0; k < 3; ++k)
                p[k] = mesh.vertices[mesh.indices[materials[m].firstIndex + i + k]].position;
            const float a[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
            const float b[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
            const float c[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            total += 0.5f * std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        }
    return total;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_EDITOR || BF2_LIGHTMAP_CHECK

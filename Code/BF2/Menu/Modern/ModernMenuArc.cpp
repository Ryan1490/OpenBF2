// [CHOSEN, not recovered] See ModernMenuArc.h.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuArc.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/RenderManager.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace modernmenu {
namespace {

const float kTurn = 3.14159265f / 180.0f;

// An element that is one mesh of its own. It is made anew when its size, its colour or an attribute changes.
class Traced : public Rml::Element
{
public:
    explicit Traced(const Rml::String& tag) : Rml::Element(tag) {}

protected:
    virtual void trace(Rml::Mesh& mesh, Rml::Vector2f size, float dp, Rml::ColourbPremultiplied colour) = 0;

    static void put(Rml::Mesh& mesh, Rml::Vector2f place, Rml::ColourbPremultiplied colour)
    {
        Rml::Vertex one;
        one.position = place;
        one.colour = colour;
        one.tex_coord = Rml::Vector2f(0.0f, 0.0f);
        mesh.vertices.push_back(one);
    }

    // The last four points of a band, across it, with the four before.
    static void join(Rml::Mesh& mesh)
    {
        const int first = static_cast<int>(mesh.vertices.size()) - 4;
        for (int here = first; here < first + 3; ++here)
            for (const int index : { here - 4, here - 3, here, here, here - 3, here + 1 })
                mesh.indices.push_back(index);
    }

    void OnRender() override
    {
        if (m_old)
        {
            m_old = false;
            Rml::Mesh mesh;
            if (GetRenderManager())
                trace(mesh, GetBox().GetSize(Rml::BoxArea::Content), GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.0f,
                      GetComputedValues().color().ToPremultiplied(GetComputedValues().opacity()));
            m_there = !mesh.indices.empty();
            if (m_there)
                m_geometry = GetRenderManager()->MakeGeometry(std::move(mesh));
        }
        if (m_there)
            m_geometry.Render(GetAbsoluteOffset(Rml::BoxArea::Content));
    }
    void OnResize() override { m_old = true; }
    void OnAttributeChange(const Rml::ElementAttributes& changed) override
    {
        Rml::Element::OnAttributeChange(changed);
        m_old = true;
    }
    void OnPropertyChange(const Rml::PropertyIdSet& changed) override
    {
        Rml::Element::OnPropertyChange(changed);
        if (changed.Contains(Rml::PropertyId::Color) || changed.Contains(Rml::PropertyId::Opacity))
            m_old = true;
    }

private:
    bool          m_old = true, m_there = false;
    Rml::Geometry m_geometry;
};

const Rml::ColourbPremultiplied kNone(0, 0, 0, 0);          // the edges fade out over one pixel: nothing smooths them otherwise

class Arc final : public Traced
{
public:
    explicit Arc(const Rml::String& tag) : Traced(tag) {}

protected:
    void trace(Rml::Mesh& mesh, Rml::Vector2f size, float /*dp*/, Rml::ColourbPremultiplied full) override
    {
        const Rml::Vector2f middle = 0.5f * size;
        const float half = 0.5f * size.y, from = GetAttribute<float>("from", 0.0f) * kTurn, to = GetAttribute<float>("to", 360.0f) * kTurn;
        const float inner = half * GetAttribute<float>("inner", 0.0f), outer = half * GetAttribute<float>("outer", 1.0f);
        if (to <= from || outer <= inner)
            return;
        const float rings[4] = { std::max(0.0f, inner - 0.5f), inner + 0.5f, outer - 0.5f, outer + 0.5f };
        const int steps = std::max(2, static_cast<int>(std::ceil((to - from) / (2.5f * kTurn))));
        for (int i = 0; i <= steps; ++i)
        {
            const float at = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
            for (int ring = 0; ring < 4; ++ring)
                put(mesh, middle + Rml::Vector2f(std::sin(at), -std::cos(at)) * rings[ring], ring == 0 || ring == 3 ? kNone : full);
            if (i)
                join(mesh);
        }
    }
};


// Rings of dashes, one within the other: <waves rings="3" wide="2.4" dash="11" gap="8"/>. The last three in dp, so that a ring of a kilometre has more dashes, not
// thicker ones.
class Waves final : public Traced
{
public:
    explicit Waves(const Rml::String& tag) : Traced(tag) {}

protected:
    void trace(Rml::Mesh& mesh, Rml::Vector2f size, float dp, Rml::ColourbPremultiplied full) override
    {
        const Rml::Vector2f middle = 0.5f * size;
        const float half = 0.5f * std::min(size.x, size.y), wide = dp * GetAttribute<float>("wide", 2.4f), dash = dp * GetAttribute<float>("dash", 11.0f);
        const float step = std::max(1.0f, dash + dp * GetAttribute<float>("gap", 8.0f)), apart = std::max(8.0f * dp, std::min(24.0f * dp, 0.17f * half));
        float seen = 1.0f;
        for (int ring = GetAttribute<int>("rings", 3); ring > 0; --ring, seen *= 0.62f)
        {
            const float outer = half - apart * static_cast<float>(GetAttribute<int>("rings", 3) - ring), inner = outer - wide;
            if (inner < 3.0f * dp)
                break;
            const auto part = [seen](Rml::byte one) { return static_cast<Rml::byte>(seen * one); };
            const Rml::ColourbPremultiplied colour(part(full.red), part(full.green), part(full.blue), part(full.alpha));
            const float across[4] = { inner - 0.5f, inner + 0.5f, outer - 0.5f, outer + 0.5f };
            const int   dashes = std::max(6, std::min(240, static_cast<int>(360.0f * kTurn * outer / step)));       // no end of them where he looks closely
            const float each = 360.0f * kTurn / static_cast<float>(dashes), arc = each * dash / step;
            const int   pieces = std::max(1, static_cast<int>(std::ceil(arc / (5.0f * kTurn))));
            for (int i = 0; i < dashes; ++i)
                for (int k = 0; k <= pieces; ++k)
                {
                    const float at = each * static_cast<float>(i) + arc * static_cast<float>(k) / static_cast<float>(pieces);
                    for (int edge = 0; edge < 4; ++edge)
                        put(mesh, middle + Rml::Vector2f(std::sin(at), -std::cos(at)) * across[edge], edge == 0 || edge == 3 ? kNone : colour);
                    if (k)
                        join(mesh);
                }
        }
    }
};

// Straight lines, each by itself: <links path="0.1 0.2 0.5 0.4 0.3 0.3 0.5 0.4" wide="1.5"/> has two of them. In parts of its own size, wide in dp. One element for
// all of a kind: a map has a hundred of them.
class Links final : public Traced
{
public:
    explicit Links(const Rml::String& tag) : Traced(tag) {}

protected:
    void trace(Rml::Mesh& mesh, Rml::Vector2f size, float dp, Rml::ColourbPremultiplied full) override
    {
        const float half = 0.5f * dp * GetAttribute<float>("wide", 1.5f);
        const Rml::String told = GetAttribute<Rml::String>("path", "");
        const float across[4] = { -half - 0.5f, -half + 0.5f, half - 0.5f, half + 0.5f };
        const char* at = told.c_str();
        for (;;)
        {
            float number[4];
            int read = 0;
            for (; read < 4; ++read)
            {
                char* end = nullptr;
                number[read] = std::strtof(at, &end);
                if (end == at)
                    break;
                at = end;
            }
            if (read < 4)
                break;
            const Rml::Vector2f from(number[0] * size.x, number[1] * size.y), to(number[2] * size.x, number[3] * size.y);
            Rml::Vector2f along = to - from;
            const float far = std::sqrt(along.x * along.x + along.y * along.y);
            if (far < 1.0f)
                continue;
            along = along / far;
            for (const Rml::Vector2f& end : { from, to })
                for (int k = 0; k < 4; ++k)
                    put(mesh, end + Rml::Vector2f(-along.y, along.x) * across[k], k == 0 || k == 3 ? kNone : full);
            join(mesh);
        }
    }
};

// A way over the map: <way path="0.1 0.2 0.5 0.4" wide="12" head="30"/>. The points in parts of its own size; it goes through all of them in one curve and ends in a
// head when that is not 0. wide and head in dp.
class Way final : public Traced
{
public:
    explicit Way(const Rml::String& tag) : Traced(tag) {}

protected:
    static float length(Rml::Vector2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }

    void trace(Rml::Mesh& mesh, Rml::Vector2f size, float dp, Rml::ColourbPremultiplied full) override
    {
        const float half = 0.5f * dp * GetAttribute<float>("wide", 10.0f), head = dp * GetAttribute<float>("head", 0.0f), dash = dp * GetAttribute<float>("dash", 0.0f);
        const bool straight = GetAttribute<int>("straight", 0) != 0;
        const Rml::String told = GetAttribute<Rml::String>("path", "");
        std::vector<Rml::Vector2f> corners, line;
        const char* at = told.c_str();
        for (;;)
        {
            char* end = nullptr;
            const float x = std::strtof(at, &end);
            if (end == at)
                break;
            at = end;
            const float y = std::strtof(at, &end);
            if (end == at)
                break;
            at = end;
            corners.push_back(Rml::Vector2f(x * size.x, y * size.y));
        }
        if (corners.size() < 2)
            return;
        for (std::size_t i = 0; i + 1 < corners.size(); ++i)            // Catmull-Rom
        {
            const Rml::Vector2f a = corners[i ? i - 1 : 0], b = corners[i], c = corners[i + 1], d = corners[std::min(i + 2, corners.size() - 1)];
            const int steps = corners.size() == 2 || straight ? 1 : 10;
            for (int k = 0; k < steps; ++k)
            {
                const float t = static_cast<float>(k) / static_cast<float>(steps);
                line.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * (t * t) + (3.0f * b - a - 3.0f * c + d) * (t * t * t)));
            }
        }
        line.push_back(corners.back());
        const Rml::Vector2f tip = line.back();
        if (head > 0.0f)                        // the band ends where the head begins
        {
            while (line.size() > 2 && length(line[line.size() - 2] - tip) < 0.8f * head)
                line.pop_back();
            const Rml::Vector2f way = tip - line[line.size() - 2];
            const float far = length(way);
            line.back() = far > 0.9f * head ? tip - way * (0.8f * head / far) : line[line.size() - 2] + way * 0.2f;
        }
        const float across[4] = { -half - 0.5f, -half + 0.5f, half - 0.5f, half + 0.5f };
        const auto band = [&](const std::vector<Rml::Vector2f>& piece) {
            for (std::size_t i = 0; i < piece.size(); ++i)
            {
                Rml::Vector2f along = piece[std::min(i + 1, piece.size() - 1)] - piece[i ? i - 1 : 0];
                const float far = length(along);
                along = far > 0.001f ? along / far : Rml::Vector2f(1.0f, 0.0f);
                for (int k = 0; k < 4; ++k)
                    put(mesh, piece[i] + Rml::Vector2f(-along.y, along.x) * across[k], k == 0 || k == 3 ? kNone : full);
                if (i)
                    join(mesh);
            }
        };
        if (dash <= 0.0f)
            band(line);
        else
        {
            std::vector<Rml::Vector2f> piece(1, line[0]);
            float left = dash;                  // of the dash, or of the gap after it
            bool on = true;
            for (std::size_t i = 1; i < line.size(); ++i)
            {
                const Rml::Vector2f way = line[i] - line[i - 1];
                const float leg = length(way);
                float gone = 0.0f;
                while (leg - gone > left)
                {
                    gone += left;
                    const Rml::Vector2f here = line[i - 1] + way * (gone / leg);
                    if (on)
                    {
                        piece.push_back(here);
                        band(piece);
                    }
                    piece.assign(1, here);
                    on = !on;
                    left = dash;
                }
                left -= leg - gone;
                piece.push_back(line[i]);
            }
            if (on && piece.size() > 1)
                band(piece);
        }
        if (head > 0.0f)
        {
            Rml::Vector2f along = tip - line.back();
            const float far = length(along);
            along = far > 0.001f ? along / far : Rml::Vector2f(1.0f, 0.0f);
            const Rml::Vector2f side(-along.y, along.x), base = tip - along * head;
            const Rml::Vector2f points[3] = { tip, base + side * (0.62f * head), base - side * (0.62f * head) };
            const Rml::Vector2f middle = (points[0] + points[1] + points[2]) / 3.0f;
            const int first = static_cast<int>(mesh.vertices.size());
            for (const Rml::Vector2f& point : points)
            {
                const Rml::Vector2f out = point - middle;
                const float away = std::max(0.001f, length(out));
                put(mesh, point - out * (0.6f / away), full);
                put(mesh, point + out * (0.9f / away), kNone);
            }
            for (const int index : { 0, 2, 4, 0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 0, 0, 5, 1 })
                mesh.indices.push_back(first + index);
        }
    }
};

} // anonymous namespace

void registerArc()
{
    static Rml::ElementInstancerGeneric<Way> s_ways;
    Rml::Factory::RegisterElementInstancer("way", &s_ways);
    static Rml::ElementInstancerGeneric<Waves> s_waves;
    Rml::Factory::RegisterElementInstancer("waves", &s_waves);
    static Rml::ElementInstancerGeneric<Links> s_links;
    Rml::Factory::RegisterElementInstancer("links", &s_links);
    static Rml::ElementInstancerGeneric<Arc> s_arcs;            // for as long as the program runs: elements ask it to let them go
    Rml::Factory::RegisterElementInstancer("arc", &s_arcs);
}

} // namespace modernmenu
#endif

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

// A way over the map, "x y x y ..." in parts of the element: <way path="..." wide="7" tail="2" head="24" fade="0.25" halo="4"/>, in dp. It widens from `tail` to `wide`, comes
// out of nothing at its beginning (`fade`: how much of it is there), ends in a slender head, and lies on a soft shadow (`halo`), so that it can be seen over snow as well.
// ticks="64": small arrows along it, so far apart. ends="1": a dot where it begins and a ring where it ends. dots="8": nothing but dots, so far apart. It goes around the
// corners in a curve, unless straight="1": then it is one already.
class Way final : public Traced
{
public:
    explicit Way(const Rml::String& tag) : Traced(tag) {}

protected:
    typedef Rml::Vector2f Place;

    static float length(Place v) { return std::sqrt(v.x * v.x + v.y * v.y); }
    static Place across(Place v) { return Place(-v.y, v.x); }
    static Rml::ColourbPremultiplied part(Rml::ColourbPremultiplied c, float much)
    {
        const auto of = [much](Rml::byte value) { return static_cast<Rml::byte>(static_cast<float>(value) * std::max(0.0f, std::min(1.0f, much)) + 0.5f); };
        return Rml::ColourbPremultiplied(of(c.red), of(c.green), of(c.blue), of(c.alpha));
    }

    // Around a middle from which all of its corners can be seen; its edge fades out over a pixel.
    static void shape(Rml::Mesh& mesh, Place middle, const std::vector<Place>& corners, Rml::ColourbPremultiplied colour)
    {
        const int first = static_cast<int>(mesh.vertices.size()), count = static_cast<int>(corners.size());
        put(mesh, middle, colour);
        for (const Place& corner : corners)
        {
            const Place out = corner - middle;
            const float away = std::max(0.001f, length(out));
            put(mesh, corner - out * (std::min(0.5f, 0.5f * away) / away), colour);
            put(mesh, corner + out * (0.6f / away), kNone);
        }
        for (int i = 0; i < count; ++i)
        {
            const int here = first + 1 + 2 * i, next = first + 1 + 2 * ((i + 1) % count);
            for (const int index : { first, here, next, here, here + 1, next, next, here + 1, next + 1 })
                mesh.indices.push_back(index);
        }
    }
    static void disc(Rml::Mesh& mesh, Place middle, float wide, Rml::ColourbPremultiplied colour)
    {
        std::vector<Place> corners;
        for (int i = 0; i < 14; ++i)
            corners.push_back(middle + Place(std::cos(6.2831853f * i / 14.0f), std::sin(6.2831853f * i / 14.0f)) * wide);
        shape(mesh, middle, corners, colour);
    }

    // `half`: of its width at each point; `edge`: over how many pixels it fades out on either side. A line that is thinner than a pixel is a paler one.
    template <class Half, class Seen>
    static void band(Rml::Mesh& mesh, const std::vector<Place>& line, Half half, float edge, Rml::ColourbPremultiplied colour, Seen seen)
    {
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            Place along = line[std::min(i + 1, line.size() - 1)] - line[i ? i - 1 : 0];
            const float far_ = length(along), wide = half(i), inner = std::max(0.0f, wide - 0.5f * std::min(1.0f, edge)), outer = wide + (edge > 1.0f ? edge : 0.5f);
            along = far_ > 0.001f ? along / far_ : Place(1.0f, 0.0f);
            const Rml::ColourbPremultiplied here = part(colour, seen(i) * std::min(1.0f, 2.0f * wide));
            const float places[4] = { -outer, -inner, inner, outer };
            for (int k = 0; k < 4; ++k)
                put(mesh, line[i] + across(along) * places[k], k == 0 || k == 3 ? kNone : here);
            if (i)
                join(mesh);
        }
    }

    std::vector<Place> placesOf(Rml::Vector2f size) const
    {
        const Rml::String told = GetAttribute<Rml::String>("path", "");
        std::vector<Place> corners;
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
            const Place one(x * size.x, y * size.y);
            if (corners.empty() || length(one - corners.back()) > 0.3f)
                corners.push_back(one);
        }
        return corners;
    }

    static std::vector<Place> curve(const std::vector<Place>& corners)          // Catmull-Rom
    {
        std::vector<Place> line;
        for (std::size_t i = 0; i + 1 < corners.size(); ++i)
        {
            const Place a = corners[i ? i - 1 : 0], b = corners[i], c = corners[i + 1], d = corners[std::min(i + 2, corners.size() - 1)];
            for (int k = 0; k < 14; ++k)
            {
                const float t = static_cast<float>(k) / 14.0f;
                line.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * (t * t) + (3.0f * b - a - 3.0f * c + d) * (t * t * t)));
            }
        }
        line.push_back(corners.back());
        return line;
    }

    void trace(Rml::Mesh& mesh, Rml::Vector2f size, float dp, Rml::ColourbPremultiplied full) override
    {
        const auto told = [this, dp](const char* name, float otherwise) { return dp * GetAttribute<float>(name, otherwise); };
        const std::vector<Place> corners = placesOf(size);
        if (corners.size() < 2)
            return;
        std::vector<Place> line = GetAttribute<int>("straight", 0) ? corners : curve(corners);
        std::vector<float> gone(1, 0.0f);
        for (std::size_t i = 1; i < line.size(); ++i)
            gone.push_back(gone.back() + length(line[i] - line[i - 1]));
        const float whole = gone.back();
        const auto at = [&](float far_, Place& along) {
            std::size_t i = 1;
            while (i + 1 < line.size() && gone[i] < far_)
                ++i;
            const Place leg = line[i] - line[i - 1];
            const float metres = std::max(0.001f, gone[i] - gone[i - 1]);
            along = leg / metres;
            return line[i - 1] + leg * std::max(0.0f, std::min(1.0f, (far_ - gone[i - 1]) / metres));
        };
        Place way;
        if (const float dots = told("dots", 0.0f))
        {
            for (float far_ = 0.6f * dots; far_ < whole; far_ += dots)
                disc(mesh, at(far_, way), 1.5f * dp, full);
            return;
        }
        const bool ends = GetAttribute<int>("ends", 0) != 0;
        const float wide = told("wide", 4.0f), tail = told("tail", wide / dp), head = std::min(told("head", 0.0f), 0.6f * whole), halo = told("halo", 0.0f), ring = ends ? 5.0f * dp : 0.0f;
        const float fade = GetAttribute<float>("fade", 1.0f), stops = whole - (head > 0.0f ? 0.74f * head : ring);
        const Place tip = line.back(), last = at(whole, way), from = line.front();
        // The band ends where the head or the ring begins, in points close enough for its width and its shade.
        std::vector<Place> body;
        std::vector<float> parts;
        for (std::size_t i = 0; i < line.size() && gone[i] < stops; ++i)
        {
            const float leg = i ? gone[i] - gone[i - 1] : 0.0f;
            for (int k = 1, pieces = static_cast<int>(leg / (24.0f * dp)); k <= pieces; ++k)
            {
                parts.push_back((gone[i - 1] + leg * k / (pieces + 1)) / whole);
                body.push_back(line[i - 1] + (line[i] - line[i - 1]) * (static_cast<float>(k) / static_cast<float>(pieces + 1)));
            }
            body.push_back(line[i]);
            parts.push_back(gone[i] / whole);
        }
        if (stops > 0.0f)
        {
            Place along;
            body.push_back(at(stops, along));
            parts.push_back(stops / whole);
        }
        const auto half = [&](std::size_t i) { return 0.5f * (tail + (wide - tail) * parts[i]); };
        const auto seen = [&](std::size_t i) { return fade + (1.0f - fade) * std::min(1.0f, 1.6f * parts[i]); };
        const Place side = across(way);
        const std::vector<Place> arrow = { tip, tip - way * head + side * (0.40f * head), tip - way * (0.74f * head), tip - way * head - side * (0.40f * head) };
        const Rml::ColourbPremultiplied dark(0, 0, 0, static_cast<Rml::byte>(0.45f * static_cast<float>(full.alpha)));
        if (halo > 0.0f && body.size() > 1)
            band(mesh, body, half, halo, dark, seen);
        if (halo > 0.0f && head > 0.0f)
        {
            const Place middle = tip - way * (0.5f * head);
            std::vector<Place> around;
            for (const Place& corner : arrow)
                around.push_back(corner + (corner - middle) * (0.35f * halo / std::max(1.0f, length(corner - middle))));
            shape(mesh, middle, around, dark);
        }
        if (body.size() > 1)
            band(mesh, body, half, 1.0f, full, seen);
        if (head > 0.0f)
            shape(mesh, tip - way * (0.5f * head), arrow, full);
        if (const float ticks = told("ticks", 0.0f))
            for (float far_ = ticks; far_ < stops - 0.35f * ticks; far_ += ticks)
            {
                Place along;
                const Place here = at(far_, along), wing = across(along) * (3.6f * dp);
                const std::vector<Place> small = { here - along * (2.6f * dp) + wing, here + along * (1.6f * dp), here - along * (2.6f * dp) - wing };
                const float shade = fade + (1.0f - fade) * std::min(1.0f, 1.6f * far_ / whole);
                band(mesh, small, [dp](std::size_t) { return 0.85f * dp; }, 1.0f, full, [shade](std::size_t) { return shade; });
            }
        if (ends)
        {
            disc(mesh, from, 3.0f * dp, full);
            std::vector<Place> circle;
            for (int i = 0; i <= 28; ++i)
                circle.push_back(last + Place(std::cos(6.2831853f * i / 28.0f), std::sin(6.2831853f * i / 28.0f)) * ring);
            band(mesh, circle, [dp](std::size_t) { return 0.9f * dp; }, 1.0f, full, [](std::size_t) { return 1.0f; });
            disc(mesh, last, 1.6f * dp, full);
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

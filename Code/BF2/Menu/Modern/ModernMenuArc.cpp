// [CHOSEN, not recovered] See ModernMenuArc.h.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuArc.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/SystemInterface.h>
#include <RmlUi/Core/Texture.h>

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

// What jams a place (docs/command-assets.md, "How it looks"): <jam look="lost" hole="1" uv="0.1 0.2 0.3" ground="..." share="0.6"/>, in the colour of the element.
// look: "lost" is short lines that jump, "snow" crackles, "waves" goes out from the craft in pieces, "glitch" shifts the map in stripes, "dead" puts the map out, "beam" is a
// plain circle, and anything with a dot is a picture of the mod, `frames` of them side by side, `rate` a second. hole: nothing of the map is seen below it. uv: where on the
// picture of the ground its square begins and how wide it is there. share: of its time that is left, below 0 for not known: then it has no edge.
class Jam final : public Rml::Element
{
public:
    explicit Jam(const Rml::String& tag) : Rml::Element(tag) {}

protected:
    void OnRender() override
    {
        const double now = Rml::GetSystemInterface() ? Rml::GetSystemInterface()->GetElapsedTime() : 0.0;
        const Rml::Vector2f size = GetBox().GetSize(Rml::BoxArea::Content);
        const Rml::String look = GetAttribute<Rml::String>("look", "");
        if (!GetRenderManager() || size.x < 4.0f || look.empty())
            return;
        const long beat = static_cast<long>(now * (look == "waves" ? 30.0 : 14.0));
        if (beat != m_beat || size != m_size)
        {
            m_beat = beat;
            m_size = size;
            build(look, static_cast<float>(std::fmod(now, 3600.0)));
        }
        const Rml::Vector2f at = GetAbsoluteOffset(Rml::BoxArea::Content);
        if (m_hasUnder)
            m_under.Render(at);
        if (m_hasPicture)
            m_picture.Render(at, m_texture);
        if (m_hasOver)
            m_over.Render(at);
        if (GetContext())
            GetContext()->RequestNextUpdate(0.03);
    }
    void OnAttributeChange(const Rml::ElementAttributes& changed) override
    {
        Rml::Element::OnAttributeChange(changed);
        m_beat = -1;
    }

private:
    typedef Rml::Vector2f Place;

    Rml::ColourbPremultiplied paint(float red, float green, float blue, float alpha) const
    {
        const float much = std::max(0.0f, std::min(1.0f, alpha * m_seen));
        const auto of = [much](float value) { return static_cast<Rml::byte>(std::max(0.0f, std::min(255.0f, value)) * much + 0.5f); };
        return Rml::ColourbPremultiplied(of(red), of(green), of(blue), static_cast<Rml::byte>(255.0f * much + 0.5f));
    }
    Rml::ColourbPremultiplied own(float alpha) const { return paint(m_colour.red, m_colour.green, m_colour.blue, alpha); }

    static int put(Rml::Mesh& mesh, Place at, Rml::ColourbPremultiplied colour, Place on = Place(0.0f, 0.0f))
    {
        Rml::Vertex one;
        one.position = at;
        one.colour = colour;
        one.tex_coord = on;
        mesh.vertices.push_back(one);
        return static_cast<int>(mesh.vertices.size()) - 1;
    }
    static void face(Rml::Mesh& mesh, int a, int b, int c, int d)
    {
        for (const int index : { a, b, c, a, c, d })
            mesh.indices.push_back(index);
    }
    static Place round(float turn) { return Place(std::sin(turn), -std::cos(turn)); }
    static float chance(int seed)                  // 0 to 1, the same for the same number
    {
        const double value = std::sin(seed * 12.9898) * 43758.5453;
        return static_cast<float>(value - std::floor(value));
    }

    // Full as far as `inner`, nothing left at `outer`. `on`: what a corner has on the picture.
    template <class On>
    void disc(Rml::Mesh& mesh, float inner, float outer, Rml::ColourbPremultiplied colour, const On& on, float torn = 0.0f, float time = 0.0f) const
    {
        const int pieces = 72;
        const int middle = put(mesh, m_middle, colour, on(m_middle));
        for (int i = 0; i <= pieces; ++i)
        {
            const float turn = 6.2831853f * static_cast<float>(i) / pieces;
            const float edge = 1.0f + torn * (0.055f * std::sin(5.0f * turn + 1.1f * time) + 0.045f * std::sin(9.0f * turn - 1.7f * time) + 0.03f * std::sin(17.0f * turn + 2.3f * time));
            const Place in = m_middle + round(turn) * (inner * edge), out = m_middle + round(turn) * (outer * edge);
            put(mesh, in, colour, on(in));
            put(mesh, out, kNone, on(out));
            if (!i)
                continue;
            const int here = static_cast<int>(mesh.vertices.size()) - 2;
            for (const int index : { middle, here - 2, here })
                mesh.indices.push_back(index);
            face(mesh, here - 2, here - 1, here + 1, here);
        }
    }
    void arc(Rml::Mesh& mesh, float radius, float wide, float from, float to, Rml::ColourbPremultiplied colour, float dash = 0.0f, float gap = 0.0f) const
    {
        const float step = dash > 0.0f ? (dash + gap) / radius : to - from, part = dash > 0.0f ? dash / radius : to - from;
        for (float at = from; at < to - 0.001f; at += std::max(0.01f, step))
        {
            const float end = std::min(to, at + part);
            const int pieces = std::max(1, static_cast<int>(std::ceil((end - at) / 0.09f)));
            for (int i = 0; i <= pieces; ++i)
            {
                const Place out = round(at + (end - at) * static_cast<float>(i) / static_cast<float>(pieces));
                const float across[4] = { radius - 0.5f * wide - 0.6f, radius - 0.5f * wide + 0.4f, radius + 0.5f * wide - 0.4f, radius + 0.5f * wide + 0.6f };
                for (int k = 0; k < 4; ++k)
                    put(mesh, m_middle + out * across[k], k == 0 || k == 3 ? kNone : colour);
                if (!i)
                    continue;
                const int here = static_cast<int>(mesh.vertices.size()) - 4;
                for (int k = 0; k < 3; ++k)
                    face(mesh, here - 4 + k, here - 3 + k, here + 1 + k, here + k);
            }
        }
    }
    float chord(float down) const { return std::sqrt(std::max(0.0f, m_half * m_half - down * down)); }
    void stripe(Rml::Mesh& mesh, float top, float bottom, Rml::ColourbPremultiplied colour) const
    {
        const float above = chord(top), below = chord(bottom);
        const int first = put(mesh, m_middle + Place(-above, top), colour);
        put(mesh, m_middle + Place(above, top), colour);
        put(mesh, m_middle + Place(below, bottom), colour);
        put(mesh, m_middle + Place(-below, bottom), colour);
        face(mesh, first, first + 1, first + 2, first + 3);
    }

    void build(const Rml::String& look, float time)
    {
        const float dp = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.0f;
        const Rml::Colourb colour = GetComputedValues().color();
        m_colour = colour;
        m_seen = GetComputedValues().opacity() * static_cast<float>(colour.alpha) / 255.0f;
        m_middle = 0.5f * m_size;
        m_half = 0.5f * std::min(m_size.x, m_size.y);
        const float share = GetAttribute<float>("share", -1.0f);
        const bool sure = share >= 0.0f, hole = GetAttribute<int>("hole", 0) != 0;
        const auto nothing = [](Place) { return Place(0.0f, 0.0f); };
        Rml::Mesh under, picture, over;
        Rml::String source;
        if (hole)
            disc(under, m_half - 1.0f, m_half, paint(9.0f, 11.0f, 19.0f, 1.0f), nothing);
        if (look == "lost")
        {
            // Short lines that jump, as many as there is room for: most are faint, a few are bright.
            const int beat = static_cast<int>(m_beat % 4096), lines = std::max(30, std::min(420, static_cast<int>(3.4f * m_half / dp)));
            for (int i = 0; i < lines; ++i)
            {
                const float down = (2.0f * chance(beat * 31 + 4 * i) - 1.0f) * (m_half - 2.0f * dp), most = chord(std::fabs(down) + dp);
                const float wide = (3.0f + 30.0f * chance(beat * 31 + 4 * i + 1) * chance(beat * 31 + 4 * i + 2)) * dp, from = (2.0f * chance(beat * 31 + 4 * i + 3) - 1.0f) * most;
                const float to = std::min(most, from + wide), light = chance(beat * 31 + 4 * i + 2);
                const Rml::ColourbPremultiplied colour_ = own(0.16f + 0.55f * light * light);
                const int first = put(over, m_middle + Place(from, down), colour_);
                put(over, m_middle + Place(to, down), colour_);
                put(over, m_middle + Place(to, down + 1.2f * dp), colour_);
                put(over, m_middle + Place(from, down + 1.2f * dp), colour_);
                face(over, first, first + 1, first + 2, first + 3);
            }
        }
        else if (look == "snow")
        {
            const float solid = sure ? 0.9f : 0.35f;
            disc(under, solid * m_half, m_half, paint(14.0f, 12.0f, 28.0f, 0.46f), nothing);
            const int beat = static_cast<int>(m_beat % 4096);
            const Place moved(chance(beat), chance(beat + 7));
            const float grain = 1.0f / (256.0f * dp);
            disc(picture, solid * m_half, m_half, own(sure ? 0.6f : 0.75f), [&](Place at) { return at * grain + moved; });
            source = "images/grain.png";
            const float band = std::fmod(70.0f * dp * time, 2.0f * m_half) - m_half;
            if (sure)                               // that of the enemy has no edge that would hold it
                stripe(over, band, std::min(m_half, band + 14.0f * dp), paint(255.0f, 255.0f, 255.0f, 0.10f));
        }
        else if (look == "waves")
        {
            disc(under, m_half - 1.0f, m_half, own(0.14f), nothing);
            for (int i = 0; i < 3; ++i)
            {
                const float out = std::fmod(0.35f * time + static_cast<float>(i) / 3.0f, 1.0f);
                for (int k = 0; k < 3 && out > 0.06f; ++k)
                    arc(over, out * m_half, 4.0f * dp, 2.094f * k + 0.3f * i, 2.094f * k + 0.3f * i + 1.25f, own(0.95f * (1.0f - out)), 8.0f * dp, 5.0f * dp);
            }
        }
        else if (look == "glitch")
        {
            float square[3] = { 0.0f, 0.0f, 0.0f };
            const Rml::String told = GetAttribute<Rml::String>("uv", "");
            const char* at = told.c_str();
            for (float& one : square)
            {
                char* end = nullptr;
                one = std::strtof(at, &end);
                at = end;
            }
            source = GetAttribute<Rml::String>("ground", "");
            const float tall = 7.0f * dp;
            const int   beat = static_cast<int>(m_beat / 2 % 4096);
            for (int i = 0; square[2] > 0.0f && static_cast<float>(i) * tall < 2.0f * m_half; ++i)
            {
                const float top = static_cast<float>(i) * tall - m_half, bottom = std::min(m_half, top + tall), wide = std::max(chord(top), chord(bottom));
                const float off = chance(beat * 41 + i) < 0.4f ? (chance(beat * 17 + 3 * i) - 0.5f) * 22.0f * dp : 0.0f;
                const auto on = [&](Place place) { return Place(square[0] + square[2] * (place.x + off) / m_size.x, square[1] + square[2] * place.y / m_size.y); };
                const Place corners[4] = { m_middle + Place(-wide, top), m_middle + Place(wide, top), m_middle + Place(wide, bottom), m_middle + Place(-wide, bottom) };
                const int first = static_cast<int>(picture.vertices.size());
                for (const Place& corner : corners)
                    put(picture, corner, paint(215.0f, 205.0f, 245.0f, 1.0f), on(corner));
                face(picture, first, first + 1, first + 2, first + 3);
            }
            disc(over, m_half - 1.0f, m_half, own(0.16f), nothing);
            for (float top = -m_half; top < m_half; top += 4.0f * dp)
                stripe(over, top, std::min(m_half, top + 1.4f * dp), paint(8.0f, 9.0f, 20.0f, 0.30f));
        }
        else if (look == "beam")                   // of a drone: its beam goes round over this
        {
            disc(under, m_half - 1.0f, m_half, own(0.07f), nothing);
            arc(over, m_half - 1.0f * dp, 2.0f * dp, 0.0f, 6.2831853f, own(0.75f));
        }
        else if (look == "dead")
        {
            // Three of them, each a little smaller: it is darkest in the middle, and its edge is torn and moves.
            for (int i = 0; i < 3; ++i)
                disc(under, (0.90f - 0.07f * i) * m_half, (0.97f - 0.07f * i) * m_half, paint(12.0f, 11.0f, 14.0f, 0.42f), nothing, 1.0f, time);
            disc(under, 0.85f * m_half, 0.95f * m_half, own(0.07f), nothing, 1.0f, time);
            for (int i = 0; i < 90; i += 2)
            {
                const float from = 6.2831853f * static_cast<float>(i) / 90.0f, edge = 1.0f + 0.055f * std::sin(5.0f * from + 1.1f * time) + 0.045f * std::sin(9.0f * from - 1.7f * time) + 0.03f * std::sin(17.0f * from + 2.3f * time);
                arc(over, 0.95f * m_half * edge, 1.5f * dp, from, from + 0.03f, own(0.55f + 0.25f * std::sin(3.0f * time)));
            }
        }
        else if (look.find('.') != Rml::String::npos)
        {
            const int frames = std::max(1, std::min(64, GetAttribute<int>("frames", 1)));
            const int frame = static_cast<int>(time * std::max(0.0f, std::min(60.0f, GetAttribute<float>("rate", 12.0f)))) % frames;
            const float left = static_cast<float>(frame) / static_cast<float>(frames), wide = 1.0f / static_cast<float>(frames);
            const Rml::ColourbPremultiplied full = own(1.0f);
            const int first = put(picture, Place(0.0f, 0.0f), full, Place(left, 0.0f));
            put(picture, Place(m_size.x, 0.0f), full, Place(left + wide, 0.0f));
            put(picture, m_size, full, Place(left + wide, 1.0f));
            put(picture, Place(0.0f, m_size.y), full, Place(left, 1.0f));
            face(picture, first, first + 1, first + 2, first + 3);
            source = look;
        }
        if (sure)                                   // what is left of its time
        {
            arc(over, m_half - 1.0f * dp, 1.5f * dp, 0.0f, 6.2831853f, own(0.35f));
            if (share > 0.004f)
                arc(over, m_half - 1.0f * dp, 3.0f * dp, 0.0f, 6.2831853f * std::min(1.0f, share), own(1.0f));
        }
        if (!source.empty() && source != m_source)
        {
            m_source = source;
            m_texture = GetRenderManager()->LoadTexture(source, GetOwnerDocument() ? GetOwnerDocument()->GetSourceURL() : Rml::String());
        }
        m_hasUnder = !under.indices.empty();
        m_hasPicture = !picture.indices.empty() && !source.empty();
        m_hasOver = !over.indices.empty();
        if (m_hasUnder)
            m_under = GetRenderManager()->MakeGeometry(std::move(under));
        if (m_hasPicture)
            m_picture = GetRenderManager()->MakeGeometry(std::move(picture));
        if (m_hasOver)
            m_over = GetRenderManager()->MakeGeometry(std::move(over));
    }

    long          m_beat = -1;
    Place         m_size = Place(0.0f, 0.0f), m_middle = Place(0.0f, 0.0f);
    float         m_half = 0.0f, m_seen = 1.0f;
    Rml::Colourb  m_colour;
    Rml::Geometry m_under, m_picture, m_over;
    Rml::Texture  m_texture;
    Rml::String   m_source;
    bool          m_hasUnder = false, m_hasPicture = false, m_hasOver = false;
};

} // anonymous namespace

void registerArc()
{
    static Rml::ElementInstancerGeneric<Jam> s_jams;
    Rml::Factory::RegisterElementInstancer("jam", &s_jams);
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

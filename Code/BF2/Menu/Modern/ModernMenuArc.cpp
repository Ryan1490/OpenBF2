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

class Arc final : public Rml::Element
{
public:
    explicit Arc(const Rml::String& tag) : Rml::Element(tag) {}

protected:
    void OnRender() override
    {
        if (m_old)
            make();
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
    void make()
    {
        m_old = false;
        const Rml::Vector2f size = GetBox().GetSize(Rml::BoxArea::Content), middle = 0.5f * size;
        const float half = 0.5f * size.y, from = GetAttribute<float>("from", 0.0f) * kTurn, to = GetAttribute<float>("to", 360.0f) * kTurn;
        const float inner = half * GetAttribute<float>("inner", 0.0f), outer = half * GetAttribute<float>("outer", 1.0f);
        m_there = to > from && outer > inner && GetRenderManager();
        if (!m_there)
            return;
        const Rml::ColourbPremultiplied full = GetComputedValues().color().ToPremultiplied(GetComputedValues().opacity()), none(0, 0, 0, 0);
        // The two curves fade out over one pixel: nothing smooths them otherwise.
        const float rings[4] = { std::max(0.0f, inner - 0.5f), inner + 0.5f, outer - 0.5f, outer + 0.5f };
        const int steps = std::max(2, static_cast<int>(std::ceil((to - from) / (2.5f * kTurn))));
        Rml::Mesh mesh;
        for (int i = 0; i <= steps; ++i)
        {
            const float at = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
            for (int ring = 0; ring < 4; ++ring)
            {
                Rml::Vertex one;
                one.position = middle + Rml::Vector2f(std::sin(at), -std::cos(at)) * rings[ring];
                one.colour = ring == 0 || ring == 3 ? none : full;
                one.tex_coord = Rml::Vector2f(0.0f, 0.0f);
                mesh.vertices.push_back(one);
            }
            for (int ring = 0; i && ring < 3; ++ring)
            {
                const int here = 4 * i + ring, before = here - 4;
                for (const int index : { before, before + 1, here, here, before + 1, here + 1 })
                    mesh.indices.push_back(index);
            }
        }
        m_geometry = GetRenderManager()->MakeGeometry(std::move(mesh));
    }

    bool          m_old = true, m_there = false;
    Rml::Geometry m_geometry;
};


// A way over the map: <way path="0.1 0.2 0.5 0.4" wide="12" head="30"/>. The points in parts of its own size; it goes through all of them in one curve and ends in a
// head when that is not 0. wide and head in dp.
class Way final : public Rml::Element
{
public:
    explicit Way(const Rml::String& tag) : Rml::Element(tag) {}

protected:
    void OnRender() override
    {
        if (m_old)
            make();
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
    static float length(Rml::Vector2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }

    void make()
    {
        m_old = m_there = false;
        const Rml::Vector2f size = GetBox().GetSize(Rml::BoxArea::Content);
        const float dp = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.0f;
        const float half = 0.5f * dp * GetAttribute<float>("wide", 10.0f), head = dp * GetAttribute<float>("head", 0.0f);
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
        if (corners.size() < 2 || !GetRenderManager())
            return;
        for (std::size_t i = 0; i + 1 < corners.size(); ++i)            // Catmull-Rom
        {
            const Rml::Vector2f a = corners[i ? i - 1 : 0], b = corners[i], c = corners[i + 1], d = corners[std::min(i + 2, corners.size() - 1)];
            const int steps = corners.size() == 2 ? 1 : 10;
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
        const Rml::ColourbPremultiplied full = GetComputedValues().color().ToPremultiplied(GetComputedValues().opacity()), none(0, 0, 0, 0);
        const float across[4] = { -half - 0.5f, -half + 0.5f, half - 0.5f, half + 0.5f };           // the edges fade out over one pixel
        Rml::Mesh mesh;
        const auto put = [&mesh](Rml::Vector2f place, Rml::ColourbPremultiplied colour) {
            Rml::Vertex one;
            one.position = place;
            one.colour = colour;
            one.tex_coord = Rml::Vector2f(0.0f, 0.0f);
            mesh.vertices.push_back(one);
        };
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            Rml::Vector2f along = line[std::min(i + 1, line.size() - 1)] - line[i ? i - 1 : 0];
            const float far = length(along);
            along = far > 0.001f ? along / far : Rml::Vector2f(1.0f, 0.0f);
            for (int k = 0; k < 4; ++k)
                put(line[i] + Rml::Vector2f(-along.y, along.x) * across[k], k == 0 || k == 3 ? none : full);
            for (int k = 0; i && k < 3; ++k)
            {
                const int here = static_cast<int>(4 * i) + k, before = here - 4;
                for (const int index : { before, before + 1, here, here, before + 1, here + 1 })
                    mesh.indices.push_back(index);
            }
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
                put(point - out * (0.6f / away), full);
                put(point + out * (0.9f / away), none);
            }
            for (const int index : { 0, 2, 4, 0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 0, 0, 5, 1 })
                mesh.indices.push_back(first + index);
        }
        m_geometry = GetRenderManager()->MakeGeometry(std::move(mesh));
        m_there = true;
    }

    bool          m_old = true, m_there = false;
    Rml::Geometry m_geometry;
};

} // anonymous namespace

void registerArc()
{
    static Rml::ElementInstancerGeneric<Way> s_ways;
    Rml::Factory::RegisterElementInstancer("way", &s_ways);
    static Rml::ElementInstancerGeneric<Arc> s_arcs;            // for as long as the program runs: elements ask it to let them go
    Rml::Factory::RegisterElementInstancer("arc", &s_arcs);
}

} // namespace modernmenu
#endif

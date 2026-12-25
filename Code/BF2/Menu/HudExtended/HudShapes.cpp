// [CHOSEN, not recovered] See HudShapes.h.
#include "HudShapes.h"
#if !DEDICATED
#include "HudExtended.h"
#include "HudQuad.h"

#include "../../External/BFMeme/Effect.h"
#include "../../External/BFMeme/System.h"
#include "../../External/BFMeme/TypeDescriptor.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

class ShapeType final : public meme::TypeDescriptor
{
public:
    ShapeType() : meme::TypeDescriptor("dice::hfe::hud::extended::Shape") {}
    meme::TypeDescriptor* getBaseType() override { return meme::Node::getClassType(); }
    meme::RuntimeObject*  create() override { return nullptr; }         // only a line of hudBuilder makes one
};

} // anonymous namespace

meme::TypeDescriptor* Shape::getClassType()
{
    static ShapeType type;
    return &type;
}

void Shape::paintSelf(meme::System* system, const meme::NodeState*, const meme::Rect* bounds, const meme::Rect* clip, meme::RenderContext* context)
{
    if (!part)
        return;
    m_system = system;
    m_context = context;
    m_clip = clip;
    m_depth = bounds->z;
    draw(*bounds);
}

void Shape::show(meme::TextureHandle texture, meme::Quad& quad)
{
    quad.clip = m_clip;
    for (meme::QuadCorner& corner : quad.corners)
        corner.z = m_depth;
    meme::drawContextTexture(m_context, m_system, texture, &quad);
}

Brush Shape::brush(const Colour& colour)
{
    return [this, colour](const Patch& patch) {
        meme::Quad quad;
        for (int i = 0; i < 4; ++i)
        {
            quad.corners[i].x = static_cast<float>(patch.at[i].x);
            quad.corners[i].y = static_cast<float>(patch.at[i].y);
            quad.corners[i].color = meme::Color{ colour.red, colour.green, colour.blue, colour.alpha * static_cast<float>(patch.seen[i]) };
        }
        keepColours(quad);
        show(0, quad);
    };
}

void Ring::draw(const meme::Rect& bounds)
{
    RingLook look;
    look.middle = Dot{ bounds.x + 0.5 * bounds.width, bounds.y + 0.5 * bounds.height };
    look.radius = 0.5 * bounds.height;
    look.wide = unitShape(m_system) * (bounds.width > 0.0f ? bounds.height / bounds.width : 1.0);
    look.pixel = pixelSize();
    look.thickness = thickness;
    look.from = from;
    look.to = to;
    look.parts = parts;
    look.gap = gap;
    const double filled = valued ? *part->bar() : 1.0;
    if (backed && filled < 1.0)
        ring(look, filled, 1.0, brush(back));
    ring(look, 0.0, filled, brush(Colour()));
}

meme::Rect Line::around() const
{
    meme::Rect out = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    if (points.empty())
        return out;
    double left = points[0].x, right = left, top = points[0].y, bottom = top;
    for (const Dot& one : points)
    {
        left = std::min(left, one.x);
        right = std::max(right, one.x);
        top = std::min(top, one.y);
        bottom = std::max(bottom, one.y);
    }
    out.x = static_cast<float>(left);
    out.y = static_cast<float>(top);
    out.width = static_cast<float>(right - left);
    out.height = static_cast<float>(bottom - top);
    return out;
}

void Line::draw(const meme::Rect& bounds)
{
    const meme::Rect own = around();
    m_at.clear();
    for (const Dot& one : points)
        m_at.push_back(Dot{ bounds.x + (own.width > 0.0f ? (one.x - own.x) * bounds.width / own.width : 0.0), bounds.y + (own.height > 0.0f ? (one.y - own.y) * bounds.height / own.height : 0.0) });
    LineLook look;
    look.thickness = thickness;
    look.arrow = arrow;
    look.wide = unitShape(m_system);
    look.pixel = pixelSize();
    look.closed = points.size() > 3 && points.front().x == points.back().x && points.front().y == points.back().y;
    line(m_at, look, brush(Colour()));
}

void Graph::draw(const meme::Rect& bounds)
{
    if (!value)
        return;
    course.read(value->value(clock()), clock().now);
    course.points(clock().now, m_at);
    const double range = most != least ? most - least : 1.0;
    for (Dot& one : m_at)
    {
        one.x = bounds.x + one.x * bounds.width;
        one.y = bounds.y + bounds.height * (1.0 - std::max(0.0, std::min(1.0, (one.y - least) / range)));
    }
    if (filled > 0.0)
        under(m_at, bounds.y + bounds.height, std::min(1.0, filled), brush(Colour()));
    LineLook look;
    look.thickness = thickness;
    look.wide = unitShape(m_system);
    look.pixel = pixelSize();
    line(m_at, look, brush(Colour()));
}

void Sprite::draw(const meme::Rect& bounds)
{
    if (!sheet)
        return;
    const int    all = std::max(1, columns * rows);
    const double gone = std::max(0.0, once ? clock().now - part->since() : clock().now) * rate;
    const int    now = once ? std::min(all - 1, static_cast<int>(std::min(gone, 1.0e6))) : static_cast<int>(std::fmod(gone, all));
    const float  wide = 1.0f / columns, high = 1.0f / rows, left = wide * (now % columns), top = high * (now / columns);
    meme::Quad   quad(&bounds, m_clip);
    showPiece(quad, left, top, left + wide, top + high);
    show(sheet, quad);
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif

// [CHOSEN, not recovered] See HudShapes.h.
#include "HudShapes.h"
#if !DEDICATED
#include "HudExtended.h"
#include "HudQuad.h"
#include "HudWarp.h"
#include "../../Game/Cameras/CameraEngine.h"
#include "../../GeomMisc/MenuRend/IMemeTexture.h"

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
    m_keeps = false;
}

bool Shape::again(std::initializer_list<double> look, const std::vector<Dot>* points)
{
    m_asked.assign(look);
    for (std::size_t i = 0; points && i < points->size(); ++i)
    {
        m_asked.push_back((*points)[i].x);
        m_asked.push_back((*points)[i].y);
    }
    if (m_asked == m_look)
    {
        for (const meme::Quad& one : m_kept)
        {
            meme::Quad quad = one;
            show(0, quad);
        }
        return true;
    }
    m_look.swap(m_asked);
    m_kept.clear();
    m_keeps = true;
    return false;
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
        if (m_keeps)
            m_kept.push_back(quad);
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
    const double filled = valued ? *part->bar() : 1.0, drawn = part->pose().draw;
    const Colour under = backed && colourAt(back) ? *colourAt(back) : Colour();
    if (again({ bounds.x, bounds.y, bounds.width, bounds.height, look.wide, look.pixel, thickness, from, to, static_cast<double>(parts), gap, filled, drawn, backed ? 1.0 : 0.0,
                under.red, under.green, under.blue, under.alpha }))
        return;
    if (backed && filled < drawn)
        ring(look, filled, drawn, brush(under));
    ring(look, 0.0, std::min(filled, drawn), brush(Colour()));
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
    if (again({ bounds.x, bounds.y, bounds.width, bounds.height, unitShape(m_system), pixelSize(), thickness, arrow, part->pose().draw }, &points))
        return;
    const meme::Rect own = around();
    m_at.clear();
    for (const Dot& one : points)
        m_at.push_back(Dot{ bounds.x + (own.width > 0.0f ? (one.x - own.x) * bounds.width / own.width : 0.0), bounds.y + (own.height > 0.0f ? (one.y - own.y) * bounds.height / own.height : 0.0) });
    LineLook look;
    look.thickness = thickness;
    look.arrow = arrow;
    look.wide = unitShape(m_system);
    look.pixel = pixelSize();
    look.closed = points.size() > 3 && points.front().x == points.back().x && points.front().y == points.back().y && part->pose().draw >= 1.0;
    firstOf(m_at, part->pose().draw, look.wide);
    line(m_at, look, brush(Colour()));
}

void Panel::draw(const meme::Rect& bounds)
{
    const Dot           at = { bounds.x, bounds.y }, to = { bounds.x + bounds.width, bounds.y + bounds.height };
    const double        wide = unitShape(m_system);
    const Colour* const colour = colourAt(border);
    if (again({ bounds.x, bounds.y, bounds.width, bounds.height, wide, pixelSize(), radius, thickness, static_cast<double>(border), colour ? colour->red : 1.0, colour ? colour->green : 1.0,
                colour ? colour->blue : 1.0, colour ? colour->alpha : 1.0 }))
        return;
    panel(at, to, radius, wide, pixelSize(), brush(Colour()));
    if (thickness <= 0.0 || border < 0)
        return;
    LineLook look;
    look.thickness = thickness;
    look.wide = wide;
    look.pixel = pixelSize();
    look.closed = true;
    const double in = 0.5 * thickness;
    line(around(Dot{ at.x + in / wide, at.y + in }, Dot{ to.x - in / wide, to.y - in }, std::max(0.0, radius - in), wide), look, brush(colour ? *colour : Colour()));
}

void Frame::draw(const meme::Rect& bounds)
{
    LineLook look;
    look.thickness = thickness;
    look.wide = unitShape(m_system);
    look.pixel = pixelSize();
    const double left = bounds.x, top = bounds.y, right = bounds.x + bounds.width, foot = bounds.y + bounds.height, drawn = std::max(0.0, std::min(1.0, part->pose().draw));
    if (again({ left, top, bounds.width, bounds.height, look.wide, look.pixel, thickness, corner, drawn }))
        return;
    if (corner * 2.0 * look.wide >= bounds.width && corner * 2.0 >= bounds.height && drawn >= 1.0)
    {
        look.closed = true;
        line({ { left, top }, { right, top }, { right, foot }, { left, foot }, { left, top } }, look, brush(Colour()));
        return;
    }
    const double across = std::min(corner / look.wide, 0.5 * bounds.width) * drawn, down = std::min(corner, 0.5 * static_cast<double>(bounds.height)) * drawn;
    if (across <= 0.0 && down <= 0.0)
        return;
    for (int i = 0; i < 4; ++i)
    {
        const double x = i == 1 || i == 2 ? right : left, y = i > 1 ? foot : top, a = i == 1 || i == 2 ? -across : across, b = i > 1 ? -down : down;
        line({ { x + a, y }, { x, y }, { x, y + b } }, look, brush(Colour()));
    }
}

void Tape::write(const std::string& words, meme::FontHandle letters, float x, float y, float seen)
{
    float wide = 0.0f;
    meme::GlyphMetrics size;
    for (const char letter : words)
        if (m_system->getGlyphMetrics(static_cast<unsigned char>(letter), letters, &size))
            wide += size.leftBearing + size.width + size.rightBearing;
    x -= 0.5f * wide;
    for (const char letter : words)
    {
        if (!m_system->getGlyphMetrics(static_cast<unsigned char>(letter), letters, &size))
            continue;
        meme::Rect place = { x + size.leftBearing, y + size.verticalOffset, size.width, size.height, m_depth };
        meme::Quad quad(&place, m_clip);
        for (meme::QuadCorner& corner : quad.corners)
            corner.color = meme::Color{ 1.0f, 1.0f, 1.0f, seen };
        meme::drawContextCharacter(m_context, m_system, static_cast<unsigned char>(letter), letters, 0, &quad);
        x += size.leftBearing + size.width + size.rightBearing;
    }
}

void Tape::draw(const meme::Rect& bounds)
{
    if (!value || span <= 0.0 || step <= 0.0)
        return;
    const bool   along = bounds.width >= bounds.height;
    const double now = value->value(clock()), length = along ? bounds.width : bounds.height, high = along ? bounds.height : bounds.width, small = step / (std::max(0, between) + 1);
    LineLook     look;
    look.thickness = thickness;
    look.wide = unitShape(m_system);
    look.pixel = pixelSize();
    const meme::FontHandle letters = m_system->loadFont(font.c_str());
    const float            tall = letters ? m_system->getFontHeight(letters) : 0.0f;
    const double           first = std::ceil((now - 0.5 * span) / small), last = std::floor((now + 0.5 * span) / small);
    if (std::fabs(first) > 1.0e15 || last - first > 400.0)          // beyond that a double does not know every whole number
        return;
    for (long long i = static_cast<long long>(first); i <= static_cast<long long>(last); ++i)
    {
        const double at = (i * small - now) / span + 0.5, seen = std::max(0.0, std::min(1.0, 5.0 * std::min(at, 1.0 - at)));      // they come and go at the ends
        const bool   large = i % (std::max(0, between) + 1) == 0;
        const double way = along ? bounds.x + at * length : bounds.y + bounds.height - at * length, stroke = high * (large ? 0.4 : 0.22);
        Colour       colour;
        colour.alpha = static_cast<float>(seen * (large ? 1.0 : 0.6));
        const Dot ends[2] = { along ? Dot{ way, bounds.y } : Dot{ bounds.x, way }, along ? Dot{ way, bounds.y + stroke } : Dot{ bounds.x + stroke, way } };
        line(ends, 2, look, brush(colour));
        if (!large || !letters)
            continue;
        double says = i * small;
        if (turn > 0.0)
            says -= std::floor(says / turn) * turn;
        std::string words;
        if (names.empty())
            words = std::to_string(static_cast<long long>(std::floor(says + 0.5)));
        else
            words = names[static_cast<size_t>(std::floor(says / step + 0.5)) % names.size()];
        if (along)
            write(words, letters, static_cast<float>(way), static_cast<float>(bounds.y + high * 0.45), static_cast<float>(seen));
        else
            write(words, letters, static_cast<float>(bounds.x + high * 0.72), static_cast<float>(way - 0.5 * tall), static_cast<float>(seen));
    }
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
    firstOf(m_at, part->pose().draw, unitShape(m_system));
    if (filled > 0.0 && !m_at.empty())
        under(m_at, bounds.y + bounds.height, std::min(1.0, filled), brush(Colour()));
    LineLook look;
    look.thickness = thickness;
    look.wide = unitShape(m_system);
    look.pixel = pixelSize();
    line(m_at, look, brush(Colour()));
}

void CameraPicture::draw(const meme::Rect& bounds)
{
    cameras::Signal            signal;
    geom::IMemeTexture* const  picture = cameras::pictureOf(camera ? camera->words(clock()) : std::string(), signal);
    const double               lost = picture ? 1.0 - signal.strength : 1.0;
    const auto                 onto = [&](meme::Quad& piece) { show(0, piece); };
    if (lost > 0.98)                                        // not its last picture: that would look like a camera that still works
    {
        noSignal(clock().now, bounds, onto);
        return;
    }
    meme::Quad quad(&bounds, m_clip);
    showPiece(quad, 0.0f, 0.0f, 1.0f, 1.0f);
    show(reinterpret_cast<meme::TextureHandle>(picture), quad);
    if (lost > 0.02)
        snow(lost, clock().now, bounds, onto);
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

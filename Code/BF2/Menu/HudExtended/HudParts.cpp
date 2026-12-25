// [CHOSEN, not recovered] See HudParts.h.
#include "HudParts.h"
#if !DEDICATED
#include "HudExtended.h"
#include "HudQuad.h"

#include "../Bf2CullNode.h"
#include "../../Game/Command/CommandLink.h"
#include "../../External/BFMeme/Node.h"
#include "../../External/BFMeme/System.h"
#include "../../External/BFMeme/TransformNode.h"
#include "../../External/BFMeme/TypeDescriptor.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const double kPi = 3.14159265358979323846;

template<class T> T* as(meme::Object* object)
{
    if (!object)
        return nullptr;
    meme::TypeDescriptor* const wanted = T::getClassType();
    for (meme::TypeDescriptor* type = object->getType(); type; type = type->getBaseType())
        if (type == wanted)
            return static_cast<T*>(object);
    return nullptr;
}

double wrapped(double degrees)
{
    degrees = std::fmod(degrees + 180.0, 360.0);
    return degrees < 0.0 ? degrees + 180.0 : degrees - 180.0;
}

float limited(double value) { return static_cast<float>(std::max(0.0, std::min(1.0, value))); }

} // anonymous namespace

float ConditionData::getFloat(meme::System*) { return m_when->isTrue(clock()) ? 1.0f : 0.0f; }

int WordsData::getCharacter(meme::System*, int character)
{
    if (m_frame != clock().frame)
    {
        m_frame = clock().frame;
        const std::string& words = m_words->words(clock());
        if (words != m_last)
        {
            // Only what is new is typed: a number that changes within a line does not begin it again.
            if (m_typed > 0.0 && (m_last.empty() || words.compare(0, m_last.size(), m_last) != 0) && m_words->fixed() == false && words.size() > 0 &&
                (m_last.empty() || words[0] != m_last[0]))
                m_since = clock().now;
            m_last = words;
            m_letters.clear();
            for (size_t i = 0; i < words.size();)
            {
                const unsigned char one = static_cast<unsigned char>(words[i]);
                const int           more = one < 0xC0 ? 0 : one < 0xE0 ? 1 : one < 0xF0 ? 2 : 3;
                int                 letter = more ? one & (0x3F >> more) : one;
                size_t              next = i + 1;
                int                 found = 0;
                for (; found < more && next < words.size() && (static_cast<unsigned char>(words[next]) & 0xC0) == 0x80; ++found, ++next)
                    letter = letter << 6 | (words[next] & 0x3F);
                if (found < more || (one & 0xC0) == 0x80)
                {
                    letter = one;                                   // a file as the editors of 2005 write it: one byte is one letter
                    next = i + 1;
                }
                m_letters.push_back(letter);
                i = next;
            }
        }
    }
    if (character < 0 || character >= static_cast<int>(m_letters.size()))
        return 0;
    if (m_typed > 0.0 && character >= static_cast<int>((clock().now - m_since) * m_typed))
        return 0;
    return m_letters[static_cast<size_t>(character)];
}

bool StageEffect::drawCharacter(meme::System* system, int character, meme::FontHandle font, int elementIndex, meme::Quad* quad, meme::RenderContext* context)
{
    meme::Rect clip;
    const meme::Rect* const     before = quad->clip;
    const meme::TextureHandle  second = quad->texture2;
    m_part.bend(*quad, clip);
    bool drawn = true;
    if (m_part.warps().any())
        m_part.warps().draw(*quad, false, [&](meme::Quad& one) { drawn = Effect::drawCharacter(system, character, font, elementIndex, &one, context) && drawn; });
    else
        drawn = Effect::drawCharacter(system, character, font, elementIndex, quad, context);
    quad->clip = before;
    quad->texture2 = second;
    return drawn;
}

bool StageEffect::drawTexture(meme::System* system, meme::TextureHandle texture, meme::Quad* quad, meme::RenderContext* context)
{
    meme::Rect              clip;
    const meme::Rect* const before = quad->clip;
    const meme::TextureHandle second = quad->texture2;
    m_part.bend(*quad, clip);
    // The painter knows no mask without a picture under it.
    const meme::TextureHandle under = texture || !quad->texture2 ? texture : white(system);
    bool                      drawn = true;
    if (m_part.warps().any())
        m_part.warps().draw(*quad, true, [&](meme::Quad& one) { drawn = Effect::drawTexture(system, under, &one, context) && drawn; });
    else
        drawn = Effect::drawTexture(system, under, quad, context);
    quad->clip = before;
    quad->texture2 = second;
    return drawn;
}

void Stage::paint(meme::System* system, const meme::NodeState* state, const meme::Rect* bounds, const meme::Rect* clip, meme::RenderContext* context)
{
    if (m_part.hidden(system))
        return;
    if (!m_part.screen.empty() && !ontoScreens())
    {
        m_part.due = clock().frame;                          // after the HUD, by itself (HudThings.cpp, paintScreens)
        return;
    }
    m_part.keep(*bounds);
    m_part.seen();
    m_part.solve();
    if (m_part.pose().alpha <= 0.0)
        return;
    const double begun = counting() ? stopwatch() : 0.0;
    if (m_part.onScreen())
    {
        const bool before = stayPut(true);
        EffectNode::paint(system, state, bounds, clip, context);
        stayPut(before);
    }
    else
        EffectNode::paint(system, state, bounds, clip, context);
    if (begun > 0.0)
        m_part.cost += stopwatch() - begun;
}

Part::Part(const std::string& called, meme::Node* named) : name(called), node(named), place(as<meme::TransformNode>(named))
{
    m_worn.set(0.35, Curve::InOut, 0.0);
    m_linked.set(0.45, Curve::InOut, 0.0);
    m_bounds.x = m_bounds.y = m_bounds.width = m_bounds.height = m_bounds.z = 0.0f;
    m_content = m_bounds;
}

Part::~Part() {}

void Part::settle(meme::System* system)
{
    m_cull = as<meme::Bf2CullNode>(system->findNamedObject((name + "CullNode").c_str()));
    if (!m_stage)
        m_stage.reset(new Stage(*this));
    if (node->getChild(1) != m_stage.get())
    {
        // A colour or a condition that a later line has given it lies around the stage now: it goes to the outside again.
        for (meme::Node* at = node->getChild(1); at; at = at->getChild(0))
            if (at->getChild(0) == m_stage.get())
            {
                at->setChild(0, m_stage->getChild(0));
                break;
            }
        m_stage->setChild(0, node->getChild(1));
        node->setChild(1, m_stage.get());
    }
    m_inside.clear();
    float left = 1.0e6f, top = 1.0e6f, right = -1.0e6f, bottom = -1.0e6f;
    for (meme::Node* at = m_stage->getChild(0); at; at = at->getChild(0))
    {
        meme::TransformNode* const inner = as<meme::TransformNode>(at);
        if (!inner || !inner->getName())
            continue;
        const Vec2 corner = inner->getPosition(), size = inner->getSize();
        left = std::min(left, corner.x);
        top = std::min(top, corner.y);
        right = std::max(right, corner.x + size.x);
        bottom = std::max(bottom, corner.y + size.y);
        if (flow == Flow::None && stagger <= 0.0)
            continue;
        if (Part* const one = parts().of(system, inner->getName()))
        {
            one->within = this;
            one->late = stagger * static_cast<double>(m_inside.size());
            m_inside.push_back(one);
        }
    }
    if (right > left)
    {
        m_content.x = left;
        m_content.y = top;
        m_content.width = right - left;
        m_content.height = bottom - top;
    }
}

void Part::unlink()
{
    if (!m_stage)
        return;
    if (node->getChild(1) == m_stage.get())
        node->setChild(1, m_stage->getChild(0));
    else
        for (meme::Node* at = node->getChild(1); at; at = at->getChild(0))
            if (at->getChild(0) == m_stage.get())
            {
                at->setChild(0, m_stage->getChild(0));
                break;
            }
    m_stage->setChild(0, nullptr);
}

bool Part::hidden(meme::System* system) const
{
    if (m_gone)
        return true;
    if (!m_cull || m_cull->fade() > 0.0f)
        return false;
    meme::Data* const when = m_cull->getDataForHud();
    return when && when->getFloat(system) == 0.0f;
}

void Part::seen()
{
    const unsigned now = clock().frame;
    if (painted != now && painted + 1 != now)
        m_shown = clock().now;
    painted = now;
}

double Part::follow(Property property, double otherwise)
{
    Held& one = held[static_cast<int>(property)];
    if (!one.value)
        return otherwise;
    const double value = one.value->value(clock());
    return one.eased ? one.ease.follow(value, clock().now) : value;
}

void Part::solve()
{
    const Clock& now = clock();
    if (m_solved == now.frame)
        return;
    m_solved = now.frame;
    Pose pose;
    const double both = follow(Property::Scale, 1.0);
    pose.scaleX = scaleX * both * follow(Property::ScaleX, 1.0);
    pose.scaleY = scaleY * both * follow(Property::ScaleY, 1.0);
    pose.rotation = turned + follow(Property::Rotation, 0.0);
    pose.offsetX = follow(Property::OffsetX, 0.0);
    pose.offsetY = follow(Property::OffsetY, 0.0);
    pose.alpha = follow(Property::Alpha, 1.0);
    pose.red = follow(Property::Red, 1.0);
    pose.green = follow(Property::Green, 1.0);
    pose.blue = follow(Property::Blue, 1.0);
    if (has(Property::Value))
        m_bar = static_cast<float>(follow(Property::Value, 0.0));
    if (has(Property::Picture))
        m_picture = held[static_cast<int>(Property::Picture)].value->said(now).c_str();
    if (!place)
    {
        // A group has no place of its own: what moves it is a way.
        pose.offsetX += follow(Property::X, 0.0);
        pose.offsetY += follow(Property::Y, 0.0);
        if (across != Free || down != Free)
        {
            const Edges edge = edges(nullptr);
            pose.offsetX += across == High ? edge.right - 400.0f : across == Low ? edge.left + 400.0f : 0.0f;
            pose.offsetY += down == High ? edge.bottom - 300.0f : down == Low ? edge.top + 300.0f : 0.0f;
        }
    }

    std::vector<std::string> sounds;
    for (Cue& cue : cues)
    {
        if (cue.event && cue.event->count != cue.seen)
        {
            cue.seen = cue.event->count;
            cue.player.start(now.now);
        }
        if (cue.when)
        {
            const bool is = cue.when->isTrue(now);
            if (is && !cue.was)
                cue.player.start(now.now);
            else if (!is && cue.player.running() && cue.player.animation()->repeat != Repeat::Once)
                cue.player.stop();
            cue.was = is;
        }
        cue.player.play(now.now, pose, sounds);
    }
    for (const std::string& sound : sounds)
        play(sound);

    if (m_cull && (in || out))
    {
        const double shown = m_cull->fade();
        meme::Data* const when = m_cull->getDataForHud();
        const bool   goes = when && when->getFloat(nullptr) == 0.0f;
        const Animation* const way = goes ? out : in;
        if (way && shown < 1.0)
            pose.join(*way, (goes ? 1.0 - shown : shown) * way->seconds);
    }
    if (within && within->stagger > 0.0)
    {
        const double here = now.now - within->m_shown - late;
        if (here < 0.0)
            pose.alpha = 0.0;
        else if (in ? here < in->seconds : here < 0.15)
        {
            if (in)
                pose.join(*in, here);
            else
                pose.alpha *= here / 0.15;
        }
    }
    for (const Shake& shake : shakes)
    {
        const double gone = shake.event->last < 0.0 ? shake.seconds : now.now - shake.event->last;
        if (gone >= 0.0 && gone < shake.seconds)
        {
            const double left = shake.strength * (1.0 - gone / shake.seconds) * (1.0 - gone / shake.seconds);
            pose.offsetX += left * std::sin(gone * 71.0 + 0.7);
            pose.offsetY += left * 0.8 * std::cos(gone * 63.0);
        }
    }
    if (sway != 0.0)
    {
        const double yaw = viewYaw(), pitch = viewPitch(), gone = m_swayed < 0.0 ? 1.0e3 : std::max(0.0, now.now - m_swayed);
        const double part = 1.0 - std::exp(-3.0 * gone / std::max(0.02, swaySeconds));
        m_slowYaw += wrapped(yaw - m_slowYaw) * part;
        m_slowPitch += wrapped(pitch - m_slowPitch) * part;
        m_swayed = now.now;
        pose.offsetX -= sway * std::max(-1.0, std::min(1.0, wrapped(yaw - m_slowYaw) / 12.0));
        pose.offsetY += sway * std::max(-1.0, std::min(1.0, wrapped(pitch - m_slowPitch) / 12.0));
    }

    m_colour = tinted ? tint : Colour();
    if (has(Property::Color))
        if (const Colour* const to = colourAt(static_cast<int>(held[static_cast<int>(Property::Color)].value->value(now))))
        {
            const Held& one = held[static_cast<int>(Property::Color)];
            const float want[4] = { to->red, to->green, to->blue, to->alpha };
            float* const is[4] = { &m_colour.red, &m_colour.green, &m_colour.blue, &m_colour.alpha };
            for (int i = 0; i < 4; ++i)
                *is[i] *= static_cast<float>(one.eased ? colourEase[i].follow(want[i], now.now) : want[i]);
        }
    double worn = 0.0;
    if (link)
    {
        // As the camera of a commander: worn below 60, torn below 25. It goes with a last flicker, and comes back with one.
        const double good = link->value(now), here = m_linked.follow(good > 0.0 ? 1.0 : 0.0, now.now);
        worn = std::max(m_worn.follow(good > 0.0 ? command::torn(static_cast<int>(good)) : 1.0, now.now), here < 1.0 ? 1.0 - 0.5 * here : 0.0);
        pose.alpha *= here;
    }
    m_pose = pose;
    for (int i = 0; i < static_cast<int>(Warp::Count); ++i)
        m_warps.strong[i] = std::max(warp[i] ? warp[i]->value(now) : 0.0, linkWarp[i] ? worn : 0.0);
    m_warps.now = now.now;
    m_warps.half = edges(nullptr).right;
}

void Part::flowAll()
{
    if (m_flowed == clock().frame)
        return;
    m_flowed = clock().frame;
    double x = 0.0, y = 0.0, tallest = 0.0;
    int    count = 0;
    for (Part* const one : m_inside)
    {
        if (!one->place || one->hidden(nullptr))
            continue;
        const Vec2   size = one->place->getSize();
        const double width = one->follow(Property::Width, size.x) * one->scaleX, height = one->follow(Property::Height, size.y) * one->scaleY;
        const double own = one->centred ? 0.5 : 0.0;
        if (flow == Flow::Grid && count && count % std::max(1, columns) == 0)
        {
            x = 0.0;
            y += tallest + gap;
            tallest = 0.0;
        }
        one->slotX = x + own * width;
        one->slotY = y + own * height;
        tallest = std::max(tallest, height);
        if (flow == Flow::Column)
            y += height + gap;
        else
            x += width + gap;
        ++count;
    }
}

void Part::put(meme::Rect& bounds)
{
    const Vec2 corner = place->getPosition();
    if (has(Property::Width))
        bounds.width = static_cast<float>(std::max(0.0, follow(Property::Width, bounds.width)));
    if (has(Property::Height))
        bounds.height = static_cast<float>(std::max(0.0, follow(Property::Height, bounds.height)));
    const float x = static_cast<float>(follow(Property::X, corner.x)), y = static_cast<float>(follow(Property::Y, corner.y));
    const float middleX = centred ? 0.5f * place->getSize().x : 0.0f, middleY = centred ? 0.5f * place->getSize().y : 0.0f;
    m_gone = false;
    if (!thing.empty())
    {
        float at = 0.0f, high = 0.0f;
        bool  ahead = false;
        const Edges edge = edges(nullptr);
        m_gone = !thingAt(nullptr, thing, at, high, ahead);
        const bool on = ahead && at >= edge.left && at <= edge.right && high >= edge.top && high <= edge.bottom;
        if (!m_gone && !on)
        {
            if (!thingAtEdge)
                m_gone = true;
            else
            {
                // On the edge in its direction, half of it away from the very end of the screen.
                const float middle = 0.5f * (edge.left + edge.right), centre = 0.5f * (edge.top + edge.bottom);
                const float halfWide = 0.5f * (edge.right - edge.left - bounds.width) - 6.0f, halfHigh = 0.5f * (edge.bottom - edge.top - bounds.height) - 6.0f;
                float       dx = at - middle, dy = high - centre;
                if (!ahead)
                    dy = std::fabs(dy) + 1.0f;               // behind him: below
                const float over = std::max(std::fabs(dx) / std::max(1.0f, halfWide), std::fabs(dy) / std::max(1.0f, halfHigh));
                if (over > 0.0f)
                {
                    dx /= over;
                    dy /= over;
                }
                at = middle + dx;
                high = centre + dy;
            }
        }
        bounds.x = at + x + middleX - 0.5f * bounds.width;
        bounds.y = high + y + middleY - 0.5f * bounds.height;
        return;
    }
    if (across == Free)
        bounds.x += x - corner.x;
    if (down == Free)
        bounds.y += y - corner.y;
    if (across != Free || down != Free)
    {
        const Edges edge = edges(nullptr);
        switch (across)
        {
        case Low: bounds.x = edge.left + x; break;
        case Middle: bounds.x = 0.5f * (edge.left + edge.right) + x + middleX - 0.5f * bounds.width; break;
        case High: bounds.x = edge.right - x - bounds.width; break;
        case Whole: bounds.x = edge.left + x; bounds.width = std::max(0.0f, edge.right - bounds.width - bounds.x); break;
        default: break;
        }
        switch (down)
        {
        case Low: bounds.y = edge.top + y; break;
        case Middle: bounds.y = 0.5f * (edge.top + edge.bottom) + y + middleY - 0.5f * bounds.height; break;
        case High: bounds.y = edge.bottom - y - bounds.height; break;
        case Whole: bounds.y = edge.top + y; bounds.height = std::max(0.0f, edge.bottom - bounds.height - bounds.y); break;
        default: break;
        }
    }
    if (within && within->flow != Flow::None)
    {
        within->flowAll();
        bounds.x += static_cast<float>(slotX);
        bounds.y += static_cast<float>(slotY);
    }
}

void Part::bend(meme::Quad& quad, meme::Rect& clip) const
{
    const meme::Rect& own = place ? m_bounds : m_content;
    const float       left = place ? own.x : m_bounds.x + own.x, top = place ? own.y : m_bounds.y + own.y;
    if (graded && own.width > 0.0f && own.height > 0.0f)
        for (meme::QuadCorner& corner : quad.corners)
        {
            const float a = limited((corner.x - left) / own.width), b = limited((corner.y - top) / own.height);
            const auto  mixed = [&](float Colour::*of) {
                const float high = corners[0].*of + (corners[1].*of - corners[0].*of) * a, low = corners[3].*of + (corners[2].*of - corners[3].*of) * a;
                return high + (low - high) * b;
            };
            corner.color.r *= mixed(&Colour::red);
            corner.color.g *= mixed(&Colour::green);
            corner.color.b *= mixed(&Colour::blue);
            corner.color.a *= mixed(&Colour::alpha);
        }
    const float red = m_colour.red * static_cast<float>(m_pose.red), green = m_colour.green * static_cast<float>(m_pose.green), blue = m_colour.blue * static_cast<float>(m_pose.blue),
                alpha = m_colour.alpha * static_cast<float>(m_pose.alpha);
    if (red != 1.0f || green != 1.0f || blue != 1.0f || alpha != 1.0f)
        for (meme::QuadCorner& corner : quad.corners)
        {
            corner.color.r *= red;
            corner.color.g *= green;
            corner.color.b *= blue;
            corner.color.a *= alpha;
        }
    if (m_pose.offsetX == 0.0 && m_pose.offsetY == 0.0 && m_pose.scaleX == 1.0 && m_pose.scaleY == 1.0 && m_pose.rotation == 0.0)
    {
        cover(quad, clip);
        return;
    }
    const double cx = left + own.width * pivotX, cy = top + own.height * pivotY;
    const double turn = m_pose.rotation * kPi / 180.0, sine = std::sin(turn), cosine = std::cos(turn);
    const double shape = m_pose.rotation != 0.0 ? unitShape(nullptr) : 1.0;     // round things stay round where a unit is wider than high
    const auto   moved = [&](double x, double y, float& outX, float& outY) {
        x = (x - cx) * m_pose.scaleX * shape;
        y = (y - cy) * m_pose.scaleY;
        outX = static_cast<float>(cx + m_pose.offsetX + (x * cosine - y * sine) / shape);
        outY = static_cast<float>(cy + m_pose.offsetY + x * sine + y * cosine);
    };
    for (meme::QuadCorner& corner : quad.corners)
        moved(corner.x, corner.y, corner.x, corner.y);
    if (m_pose.scaleX * m_pose.scaleY < 0.0)
    {
        // Seen in a mirror: the corners go round the other way, and the back of a quad is not drawn. Its picture is turned over instead.
        std::swap(quad.corners[0], quad.corners[1]);
        std::swap(quad.corners[3], quad.corners[2]);
        showPiece(quad, 1.0f, 0.0f, 0.0f, 1.0f);
    }
    if (quad.clip)
    {
        // A clip is a rectangle that stands upright: of one that is turned, the one around it.
        const meme::Rect was = *quad.clip;
        float            x[4], y[4];
        moved(was.x, was.y, x[0], y[0]);
        moved(was.x + was.width, was.y, x[1], y[1]);
        moved(was.x + was.width, was.y + was.height, x[2], y[2]);
        moved(was.x, was.y + was.height, x[3], y[3]);
        clip = was;
        clip.x = *std::min_element(x, x + 4);
        clip.y = *std::min_element(y, y + 4);
        clip.width = *std::max_element(x, x + 4) - clip.x;
        clip.height = *std::max_element(y, y + 4) - clip.y;
        quad.clip = &clip;
    }
    cover(quad, clip);
}

// A second picture lies over the rectangle that a quad is cut to.
void Part::cover(meme::Quad& quad, meme::Rect& clip) const
{
    if (!mask || quad.texture2)
        return;
    clip = place ? m_bounds : m_content;
    quad.clip = &clip;
    quad.texture2 = mask;
}

void Part::forget()
{
    for (Held& one : held)
    {
        if (one.value)
            one.value->forget();
        one.ease.forget();
    }
    for (Ease& one : colourEase)
        one.forget();
    for (Cue& cue : cues)
    {
        cue.player.stop();
        cue.seen = cue.event ? cue.event->count : 0;
        cue.was = false;
        if (cue.when)
            cue.when->forget();
    }
    for (const std::unique_ptr<Expression>& one : warp)
        if (one)
            one->forget();
    if (link)
        link->forget();
    m_worn.forget();
    m_linked.forget();
    m_swayed = -1.0;
    m_solved = m_flowed = 0;
}

Part* Parts::of(meme::System* system, const std::string& name)
{
    meme::Node* const node = system ? as<meme::Node>(system->findNamedObject(name.c_str())) : nullptr;
    if (!node)
        return nullptr;
    if (Part* const there = find(node))
        return there;
    m_all.emplace_back(new Part(name, node));
    const std::pair<const meme::Node*, Part*> entry(node, m_all.back().get());
    m_places.insert(std::upper_bound(m_places.begin(), m_places.end(), entry), entry);
    return m_all.back().get();
}

Part* Parts::find(const meme::Node* node) const
{
    size_t low = 0, high = m_places.size();
    while (low < high)
    {
        const size_t middle = (low + high) / 2;
        if (m_places[middle].first < node)
            low = middle + 1;
        else
            high = middle;
    }
    return low < m_places.size() && m_places[low].first == node ? m_places[low].second : nullptr;
}

void Parts::clear()
{
    m_all.clear();
    m_places.clear();
}

void Parts::settle(meme::System* system)
{
    for (size_t i = 0; i < m_all.size(); ++i)               // it can grow on the way: what stands in a flow
        m_all[i]->settle(system);
}

void Parts::unlink()
{
    for (const std::unique_ptr<Part>& one : m_all)
        one->unlink();
}

void Parts::forget()
{
    for (const std::unique_ptr<Part>& one : m_all)
        one->forget();
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif

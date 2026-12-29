// [CHOSEN, not recovered] See HudParts.h.
#include "HudParts.h"
#if !DEDICATED
#include "HudExtended.h"
#include "HudHits.h"
#include "HudQuad.h"

#include "../Bf2CullNode.h"
#include "../Bf2PictureNode.h"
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

int s_going = 0;                                            // around what is painted now: so many parts that are on their way out

} // anonymous namespace

float ConditionData::getFloat(meme::System*) { return m_when->isTrue(clock()) ? 1.0f : 0.0f; }

int WordsData::getCharacter(meme::System*, int character)
{
    if (m_frame != clock().frame && !(m_frame && (s_going || (m_part && m_part->goes()))))
    {
        m_frame = clock().frame;
        const std::string& words = m_words->words(clock());
        if (words != m_last)
        {
            // Only what is new is typed: a number that changes within a line does not begin it again.
            if (m_decoded > 0.0)
                m_since = clock().now;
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
    const int letter = m_letters[static_cast<size_t>(character)];
    if (m_decoded > 0.0 && letter > ' ' && clock().now - m_since < m_decoded * (character + 1.0) / m_letters.size())
    {
        static const char some[] = "ABCDEFGHJKLMNPRSTUVXYZ0123456789#%/";
        return some[static_cast<int>(chance(character * 31 + 7, static_cast<int>(std::fmod(clock().now, 3600.0) * 24.0)) * (sizeof(some) - 1))];
    }
    return letter;
}

namespace {

// The painter of 2005 moves the quad that it is given by half a unit, and whoever draws it a second time counts on that.
void asPainted(meme::Quad& quad)
{
    for (meme::QuadCorner& corner : quad.corners)
    {
        corner.x -= 0.5f;
        corner.y -= 0.5f;
    }
}

void keepShown(Part& part, const meme::Quad& quad, meme::TextureHandle texture, meme::FontHandle font, int letter, int element)
{
    if (!part.keepsPictures() || part.frozen.size() > 6000)
        return;
    part.frozen.emplace_back();
    Shown& one = part.frozen.back();
    one.quad = quad;
    one.clipped = quad.clip != nullptr;
    if (quad.clip)
        one.clip = *quad.clip;
    one.texture = texture;
    one.font = font;
    one.letter = letter;
    one.element = element;
}

} // anonymous namespace

bool StageEffect::drawCharacter(meme::System* system, int character, meme::FontHandle font, int elementIndex, meme::Quad* quad, meme::RenderContext* context)
{
    if (m_part.idle())
        return Effect::drawCharacter(system, character, font, elementIndex, quad, context);
    bool drawn = true;
    if (m_part.tints())
    {
        meme::Quad tinted = *quad;
        m_part.tintOnly(tinted);
        drawn = Effect::drawCharacter(system, character, font, elementIndex, &tinted, context);
        asPainted(*quad);
        return drawn;
    }
    if (m_part.direct())
    {
        meme::Quad moved = *quad;
        meme::Rect clip;
        m_part.bend(moved, clip);
        drawn = Effect::drawCharacter(system, character, font, elementIndex, &moved, context);
        asPainted(*quad);
        return drawn;
    }
    m_part.drawLetter(system, character, *quad, [&](int letter, meme::Quad& one) {
        keepShown(m_part, one, 0, font, letter, elementIndex);
        drawn = Effect::drawCharacter(system, letter, font, elementIndex, &one, context) && drawn;
    });
    asPainted(*quad);
    return drawn;
}

bool StageEffect::drawTexture(meme::System* system, meme::TextureHandle texture, meme::Quad* quad, meme::RenderContext* context)
{
    if (m_part.idle())
        return Effect::drawTexture(system, texture, quad, context);
    bool       drawn = true;
    meme::Quad own = *quad;
    if (m_part.tints() && (texture || !quad->texture2))
    {
        m_part.tintOnly(own);
        drawn = Effect::drawTexture(system, texture, &own, context);
        asPainted(*quad);
        return drawn;
    }
    if (m_part.direct() && (texture || !quad->texture2))
    {
        meme::Rect clip;
        m_part.bend(own, clip);
        drawn = Effect::drawTexture(system, texture, &own, context);
        asPainted(*quad);
        return drawn;
    }
    m_part.fitTo(system, texture, own);
    m_part.draw(system, texture, own, false, [&](meme::Quad& one) {
        // The painter knows no mask without a picture under it.
        const meme::TextureHandle under = texture || !one.texture2 ? texture : white(system);
        keepShown(m_part, one, under, 0, -1, 0);
        drawn = Effect::drawTexture(system, under, &one, context) && drawn;
    });
    asPainted(*quad);
    return drawn;
}

// A sheet of glass where there is none: dark and even, so that what stands on it can be read before anything.
void plainSheet(const Part& part, const std::function<void(meme::Quad&)>& onto)
{
    const meme::Rect at = part.area();
    const float strong = limited(part.glass) * limited(part.pose().alpha) * limited(part.pose().reveal) * (part.cull() ? part.cull()->fade() : 1.0f);
    meme::Quad  sheet;
    sheet.corners[0].x = sheet.corners[3].x = at.x;
    sheet.corners[1].x = sheet.corners[2].x = at.x + at.width;
    sheet.corners[0].y = sheet.corners[1].y = at.y;
    sheet.corners[2].y = sheet.corners[3].y = at.y + at.height;
    for (meme::QuadCorner& corner : sheet.corners)
    {
        corner.z = at.z;
        corner.color = meme::Color{ 0.05f, 0.07f, 0.1f, strong * (0.25f + 0.7f * static_cast<float>(part.glassDark)) };
    }
    keepColours(sheet);
    if (strong > 0.004f)
        onto(sheet);
}

void Stage::paint(meme::System* system, const meme::NodeState* state, const meme::Rect* bounds, const meme::Rect* clip, meme::RenderContext* context)
{
    if (m_part.hidden(system))
        return;
    if ((!m_part.screen.empty() || m_part.display) && !ontoScreens())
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
    const bool   apart = m_part.feels && !ontoScreens() && beginPicture();
    const bool   put = m_part.onScreen(), before = put ? stayPut(true) : false, goes = m_part.goes();
    s_going += goes ? 1 : 0;
    if (m_part.glass > 0.0 && plainGlass(m_part))
        plainSheet(m_part, [&](meme::Quad& sheet) { meme::drawContextTexture(context, system, white(system), &sheet); });
    m_part.beginLetters();
    if (m_part.warps().strong[static_cast<int>(Warp::Freeze)] > 0.5 && !m_part.frozen.empty())
        for (const Shown& one : m_part.frozen)
        {
            meme::Quad quad = one.quad;
            meme::Rect cut = one.clip;
            quad.clip = one.clipped ? &cut : nullptr;
            if (one.letter < 0)
                meme::drawContextTexture(context, system, one.texture, &quad);
            else
                meme::drawContextCharacter(context, system, one.letter, one.font, one.element, &quad);
        }
    else
    {
        m_part.frozen.clear();
        EffectNode::paint(system, state, bounds, clip, context);
    }
    const double snows = m_part.warps().strong[static_cast<int>(Warp::Snow)];
    if (snows > 0.001)
        snow(snows * m_part.pose().alpha, clock().now, m_part.area(), [&](meme::Quad& dot) { meme::drawContextTexture(context, system, white(system), &dot); });
    if (put)
        stayPut(before);
    if (apart)
        endPicture();
    s_going -= goes ? 1 : 0;
    if (begun > 0.0)
        m_part.cost += stopwatch() - begun;
}

bool uncoverNamed(const std::string& name, Uncover& out)
{
    static const char* const names[] = { "left", "right", "up", "down", "middle", "fold", "scan", "iris", "dots" };
    for (int i = 0; i < static_cast<int>(Uncover::Count); ++i)
        if (name == names[i])
            return out = static_cast<Uncover>(i), true;
    return false;
}

meme::Rect Part::own() const
{
    meme::Rect out = place ? m_bounds : m_content;
    if (!place)
    {
        out.x += m_bounds.x;
        out.y += m_bounds.y;
    }
    return out;
}

meme::Rect Part::area() const
{
    meme::Rect out = own();
    if (out.width <= 1.0f || out.height <= 1.0f)
    {
        const Edges all = wholeScreen();
        out.x = all.left;
        out.y = all.top;
        out.width = all.right - all.left;
        out.height = all.bottom - all.top;
        return out;
    }
    const double cx = out.x + out.width * pivotX, cy = out.y + out.height * pivotY;
    out.x = static_cast<float>(cx + m_pose.offsetX + (out.x - cx) * m_pose.scaleX);
    out.y = static_cast<float>(cy + m_pose.offsetY + (out.y - cy) * m_pose.scaleY);
    out.width *= static_cast<float>(std::fabs(m_pose.scaleX));
    out.height *= static_cast<float>(std::fabs(m_pose.scaleY));
    return out;
}

void Part::draw(meme::System* system, meme::TextureHandle texture, const meme::Quad& given, bool letter, const std::function<void(meme::Quad&)>& onto)
{
    const auto paint = [&](meme::Quad& one) {
        if (m_warps.any())
            m_warps.draw(one, !letter, onto);
        else
            onto(one);
    };
    uncover(given, [&](meme::Quad& quad) {
        const meme::Quad before = quad;
        meme::Rect       clip;
        bend(quad, clip);
        const meme::Quad bent = quad;
        if (fit == Fit::Round && !letter && texture && !quad.texture2)
            prolong(system, texture, before, bent, paint);
        paint(quad);
        if (m_pose.shine > 0.0 && m_pose.shine < 1.0)
            gleam(before, bent, letter, paint);
    });
}

void Part::drawLetter(meme::System* system, int character, const meme::Quad& given, const std::function<void(int, meme::Quad&)>& onto)
{
    const int    index = m_letter++;
    const double now = clock().now;
    meme::Quad   quad = given;
    if (waveHigh != 0.0)
        for (meme::QuadCorner& corner : quad.corners)
            corner.y += static_cast<float>(waveHigh * std::sin(now * 2.0 * kPi / std::max(0.05, waveSeconds) - index * 0.55));
    const auto one = [&](int letter, const meme::Quad& as) { draw(system, 0, as, true, [&](meme::Quad& out) { onto(letter, out); }); };
    if (reelSeconds > 0.0 && index < 64)
    {
        if (static_cast<int>(m_reels.size()) <= index)
            m_reels.resize(static_cast<size_t>(index) + 1);
        Reel& reel = m_reels[static_cast<size_t>(index)];
        const auto digit = [](int letter) { return letter >= '0' && letter <= '9'; };
        if (reel.now != character)
        {
            reel.since = digit(reel.now) && digit(character) ? now : -1.0e9;
            reel.before = reel.now;
            reel.now = character;
        }
        const double part = (now - reel.since) / reelSeconds;
        if (part >= 0.0 && part < 1.0)
        {
            // The old one leaves its window and the new one follows, up when it is the next, down when it is the one before.
            float left, top, right, foot;
            placeOf(quad, left, top, right, foot);
            const float high = (foot - top) * 1.2f, to = (reel.now - reel.before + 10) % 10 <= 5 ? -1.0f : 1.0f, gone = static_cast<float>(curved(Curve::InOut, part));
            for (int side = 0; side < 2; ++side)
            {
                meme::Quad copy = quad;
                for (meme::QuadCorner& corner : copy.corners)
                    corner.y += side ? to * high * (gone - 1.0f) : to * high * gone;
                meme::Rect window;
                if (cutTo(copy, window, left - 2.0f, top - 0.1f * high, right + 2.0f, foot + 0.1f * high))
                    one(side ? reel.now : reel.before, copy);
            }
            return;
        }
    }
    one(character, quad);
}

// As much of it as is uncovered, and its pieces when it is cut.
void Part::uncover(const meme::Quad& given, const std::function<void(meme::Quad&)>& onto) const
{
    const double share = std::max(0.0, std::min(1.0, m_pose.reveal));
    const bool   hides = share < 1.0 && way != Uncover::Iris;
    meme::Quad   quad = given;
    if ((!hides && pieces < 2) || given.texture2)           // a second picture lies over its clip: it cannot be cut, and fades instead
    {
        if (hides)
            for (meme::QuadCorner& corner : quad.corners)
                corner.color.a *= static_cast<float>(share);
        return onto(quad);
    }
    const meme::Rect all = own();
    const float      right = all.x + all.width, foot = all.y + all.height, wide = static_cast<float>(all.width * share), high = static_cast<float>(all.height * share);
    float            window[4] = { -1.0e6f, -1.0e6f, 1.0e6f, 1.0e6f };
    if (hides)
        switch (way)
        {
        case Uncover::Left: window[2] = all.x + wide; break;
        case Uncover::Right: window[0] = right - wide; break;
        case Uncover::Up: window[1] = foot - high; break;
        case Uncover::Down: case Uncover::Scan: window[3] = all.y + high; break;
        case Uncover::Middle: window[0] = all.x + 0.5f * (all.width - wide); window[2] = window[0] + wide; break;
        case Uncover::Fold: window[1] = all.y + 0.5f * (all.height - high); window[3] = window[1] + high; break;
        default: break;
        }
    const auto piece = [&](float left, float top, float to, float down) {
        meme::Quad part = given;
        meme::Rect clip;
        if (!cutTo(part, clip, std::max(left, window[0]), std::max(top, window[1]), std::min(to, window[2]), std::min(down, window[3])))
            return;
        const meme::Quad cut = part;
        onto(part);
        if (hides && way == Uncover::Scan)
        {
            // The edge that runs over it is bright.
            meme::Quad bright = cut;
            meme::Rect edge;
            if (cutTo(bright, edge, -1.0e6f, window[3] - 7.0f, 1.0e6f, window[3]))
            {
                bright.state0c = 2;
                onto(bright);
            }
        }
    };
    const auto dots = [&](float left, float top, float to, float down) {
        if (!hides || way != Uncover::Dots)
            return piece(left, top, to, down);
        // Small squares, each of which grows from a moment of its own on.
        float ownLeft, ownTop, ownRight, ownFoot;
        placeOf(given, ownLeft, ownTop, ownRight, ownFoot);
        ownLeft = std::max(ownLeft, left);
        ownTop = std::max(ownTop, top);
        ownRight = std::min(ownRight, to);
        ownFoot = std::min(ownFoot, down);
        const float size = std::max(6.0f, std::sqrt(std::max(0.0f, all.width * all.height) / 1400.0f));
        for (int y = static_cast<int>(std::floor((ownTop - all.y) / size)); all.y + y * size < ownFoot; ++y)
            for (int x = static_cast<int>(std::floor((ownLeft - all.x) / size)); all.x + x * size < ownRight; ++x)
            {
                const float grown = static_cast<float>(std::max(0.0, std::min(1.0, (share - 0.72 * chance(x, y + 311)) / 0.28)));
                const float cx = all.x + (x + 0.5f) * size, cy = all.y + (y + 0.5f) * size, half = 0.5f * size * grown;
                if (half > 0.0f)
                    piece(std::max(left, cx - half), std::max(top, cy - half), std::min(to, cx + half), std::min(down, cy + half));
            }
    };
    if (pieces < 2)
        return dots(-1.0e6f, -1.0e6f, 1.0e6f, 1.0e6f);
    const bool  along = all.width >= all.height;
    const float length = along ? all.width : all.height, each = std::max(0.1f, (length - static_cast<float>(between) * (pieces - 1)) / pieces);
    for (int i = 0; i < pieces; ++i)
    {
        const float from = (along ? all.x : all.y) + i * (each + static_cast<float>(between));
        if (along)
            dots(from, -1.0e6f, from + each, 1.0e6f);
        else
            dots(-1.0e6f, from, 1.0e6f, from + each);
    }
}

// A slanted gleam that runs over it. It is counted where the part is, and drawn where that is seen.
void Part::gleam(const meme::Quad& given, const meme::Quad& drawn, bool letter, const std::function<void(meme::Quad&)>& onto) const
{
    if (drawn.texture2)
        return;
    const meme::Rect all = own();
    const double     band = std::max(7.0, 0.13 * all.width), slope = 0.45, middle = all.x - band + m_pose.shine * (all.width + 2.0 * band + slope * all.height);
    const auto       bright = [&](const meme::QuadCorner& corner) {
        const double far = std::fabs(corner.x + slope * (corner.y - all.y) - middle) / band;
        return far >= 1.0 ? 0.0f : static_cast<float>((1.0 - far) * (1.0 - far) * (1.0 + 2.0 * far));
    };
    const double length = std::hypot(given.corners[1].x - given.corners[0].x, given.corners[1].y - given.corners[0].y);
    const int    count = letter ? 1 : std::max(1, std::min(40, static_cast<int>(std::ceil(length / (0.3 * band)))));
    for (int i = 0; i < count; ++i)
    {
        meme::Quad at = given, part = drawn;
        if (count > 1)
        {
            pieceOfQuad(at, given, static_cast<float>(i) / count, 0.0f, static_cast<float>(i + 1) / count, 1.0f);
            pieceOfQuad(part, drawn, static_cast<float>(i) / count, 0.0f, static_cast<float>(i + 1) / count, 1.0f);
        }
        bool any = false;
        for (int c = 0; c < 4; ++c)
        {
            const float by = bright(at.corners[c]);
            any = any || by > 0.004f;
            meme::Color& colour = part.corners[c].color;
            colour.r += (1.0f - colour.r) * 0.65f;
            colour.g += (1.0f - colour.g) * 0.65f;
            colour.b += (1.0f - colour.b) * 0.65f;
            colour.a *= by;
        }
        if (!any)
            continue;
        part.state0c = 2;
        onto(part);
    }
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
    m_picture2005 = as<meme::Bf2PictureNode>(system->findNamedObject((name + "PictureNode").c_str())) != nullptr;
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

std::string Part::shows() const
{
    std::string out = words ? words->last() : std::string();
    if (held[static_cast<int>(Property::Value)].value)
        out += '|' + std::to_string(static_cast<int>(m_bar * 1000.0f + 0.5f));
    if (held[static_cast<int>(Property::Picture)].value)
        out += '|' + std::string(m_picture);
    return out;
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

void Part::look()
{
    if (m_looked == clock().frame)
        return;
    m_looked = clock().frame;
    meme::Data* const when = m_cull ? m_cull->getDataForHud() : nullptr;
    m_goes = when && m_cull->fade() > 0.0f && when->getFloat(nullptr) == 0.0f;
}

double Part::heldNow(Held& one)
{
    if (!one.known || !(m_goes || s_going))
        one.last = one.value->value(clock());
    one.known = true;
    return one.last;
}

double Part::follow(Property property, double otherwise)
{
    Held& one = held[static_cast<int>(property)];
    if (!one.value)
        return otherwise;
    const double value = heldNow(one);
    return one.eased ? one.ease.follow(value, clock().now) : value;
}

void Part::solve()
{
    const Clock& now = clock();
    if (m_solved == now.frame)
        return;
    m_solved = now.frame;
    look();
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
    pose.reveal = follow(Property::Reveal, 1.0);
    pose.shine = follow(Property::Shine, 0.0);
    pose.draw = follow(Property::Draw, 1.0);
    if (has(Property::Value))
        m_bar = static_cast<float>(follow(Property::Value, 0.0));
    if (has(Property::Picture) && !(m_goes || s_going))
        m_picture = held[static_cast<int>(Property::Picture)].value->said(now).c_str();
    if (maskWords)
    {
        const std::string& file = maskWords->words(now);
        if (file != maskFile)
        {
            maskFile = file;
            mask = pictureIfThere(file);
        }
        if (!mask)
            pose.alpha = 0.0;
    }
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
    if (fit != Fit::None && !m_picture2005)
    {
        // A group: all in it together, about the middle of the screen.
        const Edges       all = overScreen();
        const meme::Rect& own = place ? m_bounds : m_content;
        const double      left = place ? own.x : m_bounds.x + own.x, top = place ? own.y : m_bounds.y + own.y, wide = std::max(1.0f, own.width), high = std::max(1.0f, own.height);
        double            sizeX = 1.0, sizeY = 1.0;
        if (fit == Fit::Stretch)
            sizeX = (all.right - all.left) / wide;
        else
        {
            sizeX = (fitShape > 0.0 ? fitShape * high / wide : 1.0) / std::max(0.01f, unitShape(nullptr));
            if (fit == Fit::Fill)
            {
                sizeY = std::max(1.0, std::max((all.right - all.left) / (wide * sizeX), (all.bottom - all.top) / high));
                sizeX *= sizeY;
            }
        }
        pose.scaleX *= sizeX;
        pose.scaleY *= sizeY;
        pose.offsetX += (left + wide * pivotX) * (sizeX - 1.0);
        pose.offsetY += (top + high * pivotY) * (sizeY - 1.0);
    }

    std::vector<std::string> heard;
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
        cue.player.play(now.now, pose, heard);
    }
    for (const std::string& sound : heard)
        playFor(this, sound);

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
            const double left = motion() * shake.strength * (1.0 - gone / shake.seconds) * (1.0 - gone / shake.seconds);
            pose.offsetX += left * std::sin(gone * 71.0 + 0.7);
            pose.offsetY += left * 0.8 * std::cos(gone * 63.0);
        }
    }
    const double sways = feels ? sway + lagging() : sway;
    if (sways != 0.0)
    {
        const double yaw = viewYaw(), pitch = viewPitch(), gone = m_swayed < 0.0 ? 1.0e3 : std::max(0.0, now.now - m_swayed);
        const double part = 1.0 - std::exp(-3.0 * gone / std::max(0.02, swaySeconds));
        m_slowYaw += wrapped(yaw - m_slowYaw) * part;
        m_slowPitch += wrapped(pitch - m_slowPitch) * part;
        m_swayed = now.now;
        pose.offsetX -= motion() * sways * std::max(-1.0, std::min(1.0, wrapped(yaw - m_slowYaw) / 12.0));
        pose.offsetY += motion() * sways * std::max(-1.0, std::min(1.0, wrapped(pitch - m_slowPitch) / 12.0));
    }

    const Colour* const own = tint >= 0 ? colourAt(tint) : nullptr;
    m_colour = own ? *own : Colour();
    if (has(Property::Color))
        if (const Colour* const to = colourAt(static_cast<int>(heldNow(held[static_cast<int>(Property::Color)]))))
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
    if (feels)
    {
        double x = 0.0, y = 0.0;
        blows().push(now.now, x, y);
        pose.offsetX += motion() * x;
        pose.offsetY += motion() * y;
        // It goes out and on again; or it is gone and comes back like a lamp.
        const double flicker = blows().level(Blow::Flicker, now.now), dark = blows().level(Blow::Dark, now.now);
        const int    beat = static_cast<int>(std::fmod(now.now, 3600.0) * 24.0);
        if (flicker > 0.02 && chance(beat, 41) < 0.35 + 0.3 * flicker)
            pose.alpha *= motion() > 0.5 ? 0.15 : 0.6;
        if (dark > 0.0)
            pose.alpha *= dark > 0.3 ? 0.0 : chance(beat, 43) < dark * 2.5 ? 0.1 : 1.0;
    }
    if (whole)
        pose.alpha *= seenByPlayer();
    m_pose = pose;
    for (int i = 0; i < static_cast<int>(Warp::Count); ++i)
        m_warps.strong[i] = std::max(warp[i] ? warp[i]->value(now) : 0.0, linkWarp[i] ? worn : 0.0);
    if (feels)
    {
        const struct { Blow blow; Warp warp; } same[] = { { Blow::Glitch, Warp::Glitch }, { Blow::Split, Warp::Split }, { Blow::Ghost, Warp::Ghost } };
        for (const auto& one : same)
            m_warps.strong[static_cast<int>(one.warp)] = std::max(m_warps.strong[static_cast<int>(one.warp)], blows().level(one.blow, now.now));
    }
    m_warps.now = now.now;
    m_warps.half = wholeScreen().right;
    m_warps.top = -300.0f;
    m_warps.foot = 300.0f;
    if (m_warps.strong[static_cast<int>(Warp::Roll)] > 0.001)
    {
        const meme::Rect all = area();
        m_warps.top = all.y;
        m_warps.foot = all.y + all.height;
    }
    const bool plain = !m_warps.any() && !graded && !mask && !maskWords && pieces < 2 && fit == Fit::None && waveHigh == 0.0 && reelSeconds <= 0.0 && !keepsPictures() &&
                       !(whole && (forEyes() || larger() != 1.0));
    m_idle = plain && m_pose.still() && m_colour.red == 1.0f && m_colour.green == 1.0f && m_colour.blue == 1.0f && m_colour.alpha == 1.0f;
    m_direct = plain && m_pose.reveal >= 1.0 && !(m_pose.shine > 0.0 && m_pose.shine < 1.0);
    m_tints = m_direct && !m_idle && m_pose.offsetX == 0.0 && m_pose.offsetY == 0.0 && m_pose.scaleX == 1.0 && m_pose.scaleY == 1.0 && m_pose.rotation == 0.0;
    m_sine = m_pose.rotation != 0.0 ? std::sin(m_pose.rotation * kPi / 180.0) : 0.0;
    m_cosine = m_pose.rotation != 0.0 ? std::cos(m_pose.rotation * kPi / 180.0) : 1.0;
    m_tone.red = m_colour.red * static_cast<float>(m_pose.red);
    m_tone.green = m_colour.green * static_cast<float>(m_pose.green);
    m_tone.blue = m_colour.blue * static_cast<float>(m_pose.blue);
    m_tone.alpha = m_colour.alpha * static_cast<float>(m_pose.alpha);
}

void Part::flowAll()
{
    if (m_flowed == clock().frame)
        return;
    m_flowed = clock().frame;
    if (flow == Flow::Ring)
    {
        int all = 0, at = 0;
        for (Part* const one : m_inside)
            all += one->place && !one->hidden(nullptr);
        const Vec2 whole = place ? place->getSize() : Vec2{ 0.0f, 0.0f };
        for (Part* const one : m_inside)
        {
            if (!one->place || one->hidden(nullptr))
                continue;
            const Vec2   size = one->place->getSize();
            const double width = one->follow(Property::Width, size.x) * one->scaleX, height = one->follow(Property::Height, size.y) * one->scaleY;
            const double own = one->centred ? 0.0 : 0.5, angle = 6.28318530717959 * at++ / all;
            one->slotX = 0.5 * whole.x + std::sin(angle) * gap - own * width;
            one->slotY = 0.5 * whole.y - std::cos(angle) * gap - own * height;
        }
        return;
    }
    double x = 0.0, y = 0.0, tallest = 0.0;
    int    count = 0;
    m_listWide = m_listHigh = 0.0;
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
        m_listWide = std::max(m_listWide, x + width);
        m_listHigh = std::max(m_listHigh, y + height);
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
    look();
    const Vec2 corner = place->getPosition();
    if (has(Property::Width))
        bounds.width = static_cast<float>(std::max(0.0, follow(Property::Width, bounds.width)));
    if (has(Property::Height))
        bounds.height = static_cast<float>(std::max(0.0, follow(Property::Height, bounds.height)));
    if (flow != Flow::None && flow != Flow::Ring && (bounds.width <= 0.0f || bounds.height <= 0.0f))
    {
        // A list without a size of its own is as large as what it shows: at the foot of the screen it grows upwards, in the middle it is centred.
        flowAll();
        bounds.width = bounds.width > 0.0f ? bounds.width : static_cast<float>(m_listWide);
        bounds.height = bounds.height > 0.0f ? bounds.height : static_cast<float>(m_listHigh);
    }
    const float x = static_cast<float>(follow(Property::X, corner.x)), y = static_cast<float>(follow(Property::Y, corner.y));
    const float middleX = centred ? 0.5f * place->getSize().x : 0.0f, middleY = centred ? 0.5f * place->getSize().y : 0.0f;
    m_gone = false;
    if (!thing.empty())
    {
        float at = 0.0f, high = 0.0f;
        bool  ahead = false;
        const Edges edge = wholeScreen();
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
        case Whole: bounds.x = wholeScreen().left + x; bounds.width = std::max(0.0f, wholeScreen().right - bounds.width - bounds.x); break;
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

void Part::fitTo(meme::System* system, meme::TextureHandle texture, meme::Quad& quad)
{
    if (fit == Fit::None || !m_picture2005 || !place)
        return;
    if (!m_fitted)
    {
        m_fitted = true;
        const float wide = texture ? system->getTextureWidth(texture) : 0.0f, high = texture ? system->getTextureHeight(texture) : 0.0f;
        fitted(m_bounds, wide > 0.0f && high > 0.0f ? wide / high : 1.0);
    }
    for (meme::QuadCorner& corner : quad.corners)
    {
        corner.x = m_bounds.x + (m_given.width > 0.0f ? (corner.x - m_given.x) * m_bounds.width / m_given.width : 0.0f);
        corner.y = m_bounds.y + (m_given.height > 0.0f ? (corner.y - m_given.y) * m_bounds.height / m_given.height : 0.0f);
    }
}

void Part::fitted(meme::Rect& bounds, double natural) const
{
    const Edges all = overScreen();
    if (fit == Fit::Stretch)
    {
        bounds.x = all.left;
        bounds.width = all.right - all.left;
        return;
    }
    const float middle = bounds.x + 0.5f * bounds.width;
    bounds.width = static_cast<float>(bounds.height * (fitShape > 0.0 ? fitShape : natural) / std::max(0.01f, unitShape(nullptr)));
    bounds.x = middle - 0.5f * bounds.width;
    if (fit != Fit::Fill)
        return;
    // Larger, about the middle of the screen, until none of it is free.
    float more = 1.0f;
    const auto until = [&](float edge, float side) { more = side * edge > 1.0f ? std::max(more, edge / side) : more; };
    until(all.left, bounds.x);
    until(all.right, bounds.x + bounds.width);
    until(all.top, bounds.y);
    until(all.bottom, bounds.y + bounds.height);
    bounds.x *= more;
    bounds.y *= more;
    bounds.width *= more;
    bounds.height *= more;
}

void Part::prolong(meme::System* system, meme::TextureHandle texture, const meme::Quad& given, const meme::Quad& drawn, const std::function<void(meme::Quad&)>& onto) const
{
    const meme::QuadCorner (&at)[4] = drawn.corners;
    const float kNear = 0.05f;
    if (std::fabs(at[0].y - at[1].y) > kNear || std::fabs(at[0].x - at[3].x) > kNear || at[1].x <= at[0].x || at[3].y <= at[0].y)
        return;                                              // it is turned, or in a mirror
    const meme::Rect& own = place ? m_bounds : m_content;
    const float       ownLeft = place ? own.x : m_bounds.x + own.x, ownTop = place ? own.y : m_bounds.y + own.y;
    const Edges       all = overScreen();
    const float       x[4] = { all.left, at[0].x, at[1].x, all.right }, y[4] = { all.top, at[0].y, at[3].y, all.bottom };
    const bool        to[2][2] = { { given.corners[0].x <= ownLeft + 0.5f, given.corners[1].x >= ownLeft + own.width - 0.5f },
                                   { given.corners[0].y <= ownTop + 0.5f, given.corners[3].y >= ownTop + own.height - 0.5f } };
    const float wide = std::max(1.0f, system->getTextureWidth(texture)), high = std::max(1.0f, system->getTextureHeight(texture));
    const float u[3][2] = { { 0.5f / wide, 0.5f / wide }, { 0.0f, 1.0f }, { 1.0f - 0.5f / wide, 1.0f - 0.5f / wide } };
    const float v[3][2] = { { 0.5f / high, 0.5f / high }, { 0.0f, 1.0f }, { 1.0f - 0.5f / high, 1.0f - 0.5f / high } };
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
        {
            if ((row == 1 && column == 1) || (column != 1 && !to[0][column / 2]) || (row != 1 && !to[1][row / 2]) || x[column + 1] <= x[column] + kNear || y[row + 1] <= y[row] + kNear)
                continue;
            meme::Quad band = drawn;
            const int  corner[4][2] = { { column, row }, { column + 1, row }, { column + 1, row + 1 }, { column, row + 1 } };
            for (int i = 0; i < 4; ++i)
            {
                band.corners[i].x = x[corner[i][0]];
                band.corners[i].y = y[corner[i][1]];
            }
            showPiece(band, u[column][0], v[row][0], u[column][1], v[row][1]);
            onto(band);
        }
}

void Part::bend(meme::Quad& quad, meme::Rect& clip) const
{
    const meme::Rect& own = place ? m_bounds : m_content;
    const float       left = place ? own.x : m_bounds.x + own.x, top = place ? own.y : m_bounds.y + own.y;
    Colour corners[4];
    for (int i = 0; graded && i < 4; ++i)
        if (const Colour* const one = colourAt(grades[i]))
            corners[i] = *one;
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
    if (whole)
    {
        grown(quad, clip);
        if (forEyes())
            for (meme::QuadCorner& corner : quad.corners)
                forEyes(corner.color.r, corner.color.g, corner.color.b);
    }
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
    const double sine = m_sine, cosine = m_cosine;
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
    if (quad.texture2)
        return;
    if (mask)
    {
        clip = place ? m_bounds : m_content;
        quad.clip = &clip;
        quad.texture2 = mask;
        return;
    }
    if (way != Uncover::Iris || m_pose.reveal >= 1.0)
        return;
    if (quad.clip)                                           // it is cut already: it fades in its place
    {
        for (meme::QuadCorner& corner : quad.corners)
            corner.color.a *= static_cast<float>(std::max(0.0, m_pose.reveal));
        return;
    }
    // Through a round opening that grows until all of it is seen.
    const meme::Rect all = area();
    const double     shaped = std::max(0.01f, unitShape(nullptr));
    const float      half = static_cast<float>(std::max(0.0, m_pose.reveal) * 0.53 * std::hypot(all.width * shaped, all.height)), across = static_cast<float>(half / shaped);
    clip.x = all.x + 0.5f * all.width - across;
    clip.y = all.y + 0.5f * all.height - half;
    clip.width = std::max(0.01f, 2.0f * across);
    clip.height = std::max(0.01f, 2.0f * half);
    clip.z = 0.0f;
    quad.clip = &clip;
    quad.texture2 = disc(nullptr);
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
    m_reels.clear();
    frozen.clear();
    sounds.known = false;
    for (PartSounds::One& one : sounds.all)
    {
        one.voice = 0;
        if (one.is)
            one.is->forget();
    }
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
    if (m_places.size() < 4 * m_all.size())                  // never more than a quarter of it is taken
    {
        m_places.assign(std::max<size_t>(256, 2 * m_places.size()), std::pair<const meme::Node*, Part*>(nullptr, nullptr));
        for (const std::unique_ptr<Part>& one : m_all)
            m_places[slotOf(one->node)] = std::pair<const meme::Node*, Part*>(one->node, one.get());
    }
    else
        m_places[slotOf(node)] = std::pair<const meme::Node*, Part*>(node, m_all.back().get());
    return m_all.back().get();
}

// Of that node, or the free one where it would go.
size_t Parts::slotOf(const meme::Node* node) const
{
    const size_t most = m_places.size() - 1;                 // a power of two, less one
    size_t       at = (reinterpret_cast<std::uintptr_t>(node) >> 4) * 0x9E3779B1u & most;
    while (m_places[at].first && m_places[at].first != node)
        at = (at + 1) & most;
    return at;
}

Part* Parts::find(const meme::Node* node) const
{
    return m_places.empty() ? nullptr : m_places[slotOf(node)].second;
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

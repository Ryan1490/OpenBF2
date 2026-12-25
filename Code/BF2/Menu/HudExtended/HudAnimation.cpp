// [CHOSEN, not recovered] See HudAnimation.h.
#include "HudAnimation.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const double kPi = 3.14159265358979323846;

bool alike(const std::string& a, const char* b)
{
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i)
    {
        const char one = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] + 32) : a[i];
        const char two = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] + 32) : b[i];
        if (one != two)
            return false;
    }
    return i == a.size() && !b[i];
}

const char* const kCurves[] = { "linear", "in", "out", "inOut", "back", "bounce", "elastic", "steps" };
const char* const kProperties[] = { "X", "Y", "Width", "Height", "OffsetX", "OffsetY", "Scale", "ScaleX", "ScaleY", "Rotation", "Alpha", "Red", "Green", "Blue", "Color", "Value",
                                    "Picture" };

double bounced(double p)
{
    const double n = 7.5625, d = 2.75;
    if (p < 1.0 / d)
        return n * p * p;
    if (p < 2.0 / d)
        return p -= 1.5 / d, n * p * p + 0.75;
    if (p < 2.5 / d)
        return p -= 2.25 / d, n * p * p + 0.9375;
    return p -= 2.625 / d, n * p * p + 0.984375;
}

} // anonymous namespace

double curved(Curve curve, double p)
{
    if (p <= 0.0)
        return 0.0;
    if (p >= 1.0)
        return 1.0;
    switch (curve)
    {
    case Curve::In: return p * p * p;
    case Curve::Out: return 1.0 - (1.0 - p) * (1.0 - p) * (1.0 - p);
    case Curve::InOut: return p < 0.5 ? 4.0 * p * p * p : 1.0 - 4.0 * (1.0 - p) * (1.0 - p) * (1.0 - p);
    case Curve::Back: { const double s = 1.70158, q = p - 1.0; return 1.0 + (s + 1.0) * q * q * q + s * q * q; }
    case Curve::Bounce: return bounced(p);
    case Curve::Elastic: return 1.0 + std::pow(2.0, -10.0 * p) * std::sin((p * 10.0 - 0.75) * 2.0 * kPi / 3.0);
    case Curve::Steps: return 0.0;
    default: return p;
    }
}

const char* curveName(Curve curve) { return kCurves[static_cast<int>(curve)]; }

bool curveNamed(const std::string& name, Curve& out)
{
    for (int i = 0; i < static_cast<int>(Curve::Count); ++i)
        if (alike(name, kCurves[i]))
            return out = static_cast<Curve>(i), true;
    return false;
}

const char* propertyName(Property property) { return kProperties[static_cast<int>(property)]; }

bool propertyNamed(const std::string& name, Property& out)
{
    for (int i = 0; i < static_cast<int>(Property::Count); ++i)
        if (alike(name, kProperties[i]))
            return out = static_cast<Property>(i), true;
    return false;
}

bool inAnimations(Property property) { return property >= Property::OffsetX && property <= Property::Blue; }

double neutral(Property property)
{
    switch (property)
    {
    case Property::Scale: case Property::ScaleX: case Property::ScaleY: case Property::Alpha: case Property::Red: case Property::Green: case Property::Blue: return 1.0;
    default: return 0.0;
    }
}

void Ease::set(double seconds, Curve curve, double delay)
{
    m_seconds = std::max(0.0, seconds);
    m_delay = std::max(0.0, delay);
    m_curve = curve;
}

double Ease::follow(double target, double now)
{
    if (!m_known || now < m_since)
    {
        m_known = true;
        m_from = m_to = target;
        m_since = now - m_seconds - m_delay;
        return target;
    }
    const auto place = [&] {
        const double gone = now - m_since - m_delay;
        return m_seconds <= 0.0 ? (gone >= 0.0 ? m_to : m_from) : m_from + (m_to - m_from) * curved(m_curve, gone / m_seconds);
    };
    if (target != m_to)
    {
        m_from = place();
        // While it is still on its way it does not wait again: a number that goes on falling would never move.
        m_since = now - (now - m_since < m_seconds + m_delay ? std::min(m_delay, now - m_since) : 0.0);
        m_to = target;
    }
    return place();
}

void Animation::add(const Key& key)
{
    const auto after = std::upper_bound(keys.begin(), keys.end(), key, [](const Key& a, const Key& b) { return a.time < b.time; });
    keys.insert(after, key);
}

void Animation::add(const SoundKey& sound)
{
    const auto after = std::upper_bound(sounds.begin(), sounds.end(), sound, [](const SoundKey& a, const SoundKey& b) { return a.time < b.time; });
    sounds.insert(after, sound);
}

bool Animation::has(Property property) const
{
    return std::any_of(keys.begin(), keys.end(), [&](const Key& key) { return key.property == property; });
}

double Animation::at(Property property, double time) const
{
    const Key* before = nullptr;
    for (const Key& key : keys)
    {
        if (key.property != property)
            continue;
        if (key.time > time)
        {
            // Before its first key it comes from what leaves the part as it is.
            const double from = before ? before->value : neutral(property), begin = before ? before->time : 0.0;
            return from + (key.value - from) * curved(key.curve, key.time > begin ? (time - begin) / (key.time - begin) : 1.0);
        }
        before = &key;
    }
    return before ? before->value : neutral(property);
}

double Animation::folded(double gone, bool& over) const
{
    over = false;
    const double length = std::max(1.0e-3, seconds);
    if (gone < length)
        return std::max(0.0, gone);
    if (repeat == Repeat::Once)
    {
        over = true;
        return length;
    }
    if (repeat == Repeat::Loop)
        return std::fmod(gone, length);
    const double turn = std::fmod(gone, 2.0 * length);
    return turn < length ? turn : 2.0 * length - turn;
}

void Pose::join(const Animation& animation, double time)
{
    const double scale = animation.at(Property::Scale, time);
    offsetX += animation.at(Property::OffsetX, time);
    offsetY += animation.at(Property::OffsetY, time);
    scaleX *= scale * animation.at(Property::ScaleX, time);
    scaleY *= scale * animation.at(Property::ScaleY, time);
    rotation += animation.at(Property::Rotation, time);
    alpha *= animation.at(Property::Alpha, time);
    red *= animation.at(Property::Red, time);
    green *= animation.at(Property::Green, time);
    blue *= animation.at(Property::Blue, time);
}

bool Pose::still() const
{
    return offsetX == 0.0 && offsetY == 0.0 && scaleX == 1.0 && scaleY == 1.0 && rotation == 0.0 && alpha == 1.0 && red == 1.0 && green == 1.0 && blue == 1.0;
}

void Player::start(double now)
{
    m_began = std::max(0.0, now);
    m_last = -1.0;
}

bool Player::play(double now, Pose& pose, std::vector<std::string>& sounds)
{
    if (!m_animation || m_began < 0.0)
        return false;
    bool         over = false;
    const double gone = std::max(0.0, now - m_began), time = m_animation->folded(gone, over), length = std::max(1.0e-3, m_animation->seconds);
    // Of the round it is in: a sound at its very beginning counts too, and one that a long picture has jumped over.
    const double round = over ? 0.0 : std::floor(gone / length) * length;
    for (const SoundKey& sound : m_animation->sounds)
    {
        const double when = round + std::min(sound.time, length);
        if (when <= gone && when > m_last)
            sounds.push_back(sound.sound);
    }
    m_last = gone;
    if (over)
    {
        m_began = -1.0;
        return false;
    }
    pose.join(*m_animation, time);
    return true;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

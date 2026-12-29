// [CHOSEN, not recovered] docs/death-camera.md. The contract is in the header.
#include "DeathRules.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace dice {
namespace hfe {
namespace feel {

using namespace said;

const std::vector<std::string>& Fall::lines()
{
    static const std::vector<std::string> names = { "active", "kick", "fall", "blast", "look", "fade", "head", "revive", "rise", "distance" };
    return names;
}

bool Fall::says(const std::string& line, const Words& words, std::string& complaint)
{
    if (line == "active")
        return onOff(words, active, complaint);
    if (line == "kick")
        return one(words, 0.0f, 45.0f, kick, complaint);
    if (line == "fall")
        return one(words, 0.0f, 1.0f, fall, complaint);
    if (line == "blast")
        return one(words, 0.0f, 1.0f, blast, complaint);
    if (line == "look")
        return one(words, 0.0f, 120.0f, look, complaint);
    if (line == "fade")
        return one(words, 0.0f, 100.0f, fade, complaint);
    if (line == "head")
        return one(words, 0.0f, 5.0f, head, complaint);
    if (line == "revive")
        return one(words, 0.0f, 5.0f, revive, complaint);
    if (line == "rise")
        return one(words, 0.1f, 20.0f, rise, complaint);
    if (line == "distance")
        return one(words, 0.0f, 100.0f, distance, complaint);
    return complaint = kUnknown, false;
}

std::string Fall::script() const
{
    std::ostringstream out;
    const char* const  name = "ObjectTemplate.deathCamera.";
    out << name << "active " << (active ? 1 : 0) << '\n' << name << "kick " << kick << '\n' << name << "fall " << fall << '\n' << name << "blast " << blast << '\n'
        << name << "look " << look << '\n' << name << "fade " << fade << '\n' << name << "head " << head << '\n' << name << "revive " << revive << '\n'
        << name << "rise " << rise << '\n' << name << "distance " << distance << '\n';
    return out.str();
}

// ---- turns

namespace {

const float kDegree = 57.2957795f;
const float kLean = 60.0f;                  // degrees that his view leans to the side at the most
const float kSkin = 0.12f;                  // metres to whatever is solid
const float kFloor = 0.16f;                 // and to the ground
const float kDips = 0.09f, kDark = 0.03f, kClears = 0.08f;                    // seconds into the black, of it, and out of it
const float kSeat = 0.3f;                   // seconds that he still sits in a vehicle that has burst

Point sum(const Point& a, const Point& b, float part = 1.0f) { return Point{ a.x + b.x * part, a.y + b.y * part, a.z + b.z * part }; }
Point less(const Point& a, const Point& b) { return Point{ a.x - b.x, a.y - b.y, a.z - b.z }; }
float dot(const Point& a, const Point& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(const Point& a) { return std::sqrt(dot(a, a)); }
float wrapped(float degrees) { return std::remainder(degrees, 360.0f); }
float eased(float part) { part = within(part, 0.0f, 1.0f); return part * part * (3.0f - 2.0f * part); }
float soft(float seconds, float time) { return 1.0f - std::exp(-seconds / time); }

Turn times(const Turn& a, const Turn& b)    // first b, then a
{
    Turn c;
    c.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    c.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    c.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    c.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return c;
}
Turn back(const Turn& a) { Turn b; b.x = -a.x; b.y = -a.y; b.z = -a.z; b.w = a.w; return b; }
Point turned(const Turn& q, const Point& v)
{
    Turn p;
    p.x = v.x; p.y = v.y; p.z = v.z; p.w = 0.0f;
    const Turn r = times(times(q, p), back(q));
    return Point{ r.x, r.y, r.z };
}
Turn between(const Turn& a, Turn b, float part)         // the short way
{
    float same = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (same < 0.0f)
    {
        b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w;
        same = -same;
    }
    float of = 1.0f - part, to = part;
    if (same < 0.9995f)
    {
        const float angle = std::acos(same), whole = std::sin(angle);
        of = std::sin(of * angle) / whole;
        to = std::sin(to * angle) / whole;
    }
    Turn c;
    c.x = of * a.x + to * b.x; c.y = of * a.y + to * b.y; c.z = of * a.z + to * b.z; c.w = of * a.w + to * b.w;
    const float size = std::sqrt(c.x * c.x + c.y * c.y + c.z * c.z + c.w * c.w);
    c.x /= size; c.y /= size; c.z /= size; c.w /= size;
    return c;
}

Point levelRight(float yaw) { return Point{ std::cos(yaw / kDegree), 0.0f, -std::sin(yaw / kDegree) }; }
Point levelUp(float yaw, float pitch)
{
    const float y = yaw / kDegree, p = pitch / kDegree;
    return Point{ -std::sin(p) * std::sin(y), std::cos(p), -std::sin(p) * std::cos(y) };
}

// Looks from there at something.
Turn at(const Point& from, const Point& to, float otherwise)
{
    const Point way = less(to, from);
    const float flat = std::sqrt(way.x * way.x + way.z * way.z);
    Held held;
    held.yaw = flat > 0.05f ? std::atan2(way.x, way.z) * kDegree : otherwise;
    held.pitch = std::atan2(way.y, flat) * kDegree;
    return turnOf(held);
}

float free(const Point& from, const Point& way, float most, const Eye& eye)
{
    const mapviews::Met met = eye(from, way, most + kSkin);
    return met.what == mapviews::Sky ? most : within(met.distance - kSkin, 0.0f, most);
}

// From one place to the next, and stopped by what stands between; never lower than just above the ground.
Point moved(const Point& from, const Point& to, const Eye& eye)
{
    const Point way = less(to, from);
    const float far = length(way);
    Point       here = to;
    if (far > 0.001f)
    {
        const Point one = { way.x / far, way.y / far, way.z / far };
        here = sum(from, one, free(from, one, far, eye));
    }
    const Point down = { 0.0f, -1.0f, 0.0f }, above = { here.x, here.y + 0.35f, here.z };
    const mapviews::Met met = eye(above, down, 0.35f + kFloor);
    if (met.what != mapviews::Sky)
        here.y = above.y - met.distance + kFloor;
    return here;
}

} // anonymous namespace

Stand standOf(const float m[16])
{
    Stand stand;
    stand.at = Point{ m[12], m[13], m[14] };
    // Its columns are right, up and ahead.
    const float trace = m[0] + m[5] + m[10];
    Turn&       q = stand.turn;
    if (trace > 0.0f)
    {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s; q.x = (m[6] - m[9]) / s; q.y = (m[8] - m[2]) / s; q.z = (m[1] - m[4]) / s;
    }
    else if (m[0] > m[5] && m[0] > m[10])
    {
        const float s = std::sqrt(1.0f + m[0] - m[5] - m[10]) * 2.0f;
        q.w = (m[6] - m[9]) / s; q.x = 0.25f * s; q.y = (m[4] + m[1]) / s; q.z = (m[8] + m[2]) / s;
    }
    else if (m[5] > m[10])
    {
        const float s = std::sqrt(1.0f + m[5] - m[0] - m[10]) * 2.0f;
        q.w = (m[8] - m[2]) / s; q.x = (m[4] + m[1]) / s; q.y = 0.25f * s; q.z = (m[9] + m[6]) / s;
    }
    else
    {
        const float s = std::sqrt(1.0f + m[10] - m[0] - m[5]) * 2.0f;
        q.w = (m[1] - m[4]) / s; q.x = (m[8] + m[2]) / s; q.y = (m[9] + m[6]) / s; q.z = 0.25f * s;
    }
    q = between(q, q, 0.0f);                // the bones of a body are not quite of length one
    return stand;
}

void matrixOf(const Stand& stand, float m[16])
{
    const Point right = turned(stand.turn, Point{ 1.0f, 0.0f, 0.0f }), up = turned(stand.turn, Point{ 0.0f, 1.0f, 0.0f }), ahead = turned(stand.turn, Point{ 0.0f, 0.0f, 1.0f });
    const float all[16] = { right.x, right.y, right.z, 0.0f, up.x, up.y, up.z, 0.0f, ahead.x, ahead.y, ahead.z, 0.0f, stand.at.x, stand.at.y, stand.at.z, 1.0f };
    std::copy(all, all + 16, m);
}

Held heldOf(const Turn& turn)
{
    const Point right = turned(turn, Point{ 1.0f, 0.0f, 0.0f }), up = turned(turn, Point{ 0.0f, 1.0f, 0.0f }), ahead = turned(turn, Point{ 0.0f, 0.0f, 1.0f });
    Held held;
    held.pitch = std::asin(within(ahead.y, -1.0f, 1.0f)) * kDegree;
    // Straight up or down it is his up that says where he faces.
    const float flat = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
    held.yaw = flat > 0.01f ? std::atan2(ahead.x, ahead.z) * kDegree : std::atan2(-up.x * ahead.y, -up.z * ahead.y) * kDegree;
    held.roll = std::atan2(dot(right, levelUp(held.yaw, held.pitch)), dot(right, levelRight(held.yaw))) * kDegree;
    return held;
}

Turn turnOf(const Held& held)
{
    const float y = 0.5f * held.yaw / kDegree, p = -0.5f * held.pitch / kDegree, r = 0.5f * held.roll / kDegree;
    Turn yaw, pitch, roll;
    yaw.y = std::sin(y); yaw.w = std::cos(y);
    pitch.x = std::sin(p); pitch.w = std::cos(p);
    roll.z = std::sin(r); roll.w = std::cos(r);
    return times(times(yaw, pitch), roll);
}

// ---- how it goes on

void LastView::begins(const Moment& now)
{
    m_state = Lies;
    m_at = 0.0f;
    m_eyes = m_view.turn;
    m_head = now.head.turn;
    m_held = m_goes = heldOf(m_view.turn);
    m_high = now.head.at.y;
    m_speed = m_fastest = m_thud = m_rests = 0.0f;
    m_landed = -1.0f;
    m_looks[0] = m_looks[1] = m_aims[0] = m_aims[1] = m_due = 0.0f;
    m_total = (std::max)(1.0f, now.left);
    m_cause = now.cause;
    m_from[0] = now.from[0];
    m_from[1] = now.from[1];
    m_strength = within(now.strength, 0.0f, 1.0f);
}

// His body has turned by so much since the last picture. It is added up from one to the next: as a share of how it has turned since he fell,
// the view would spring to the other side once an explosion turns him over by more than half.
void LastView::turns(Turn by, float share)
{
    if (by.w < 0.0f)
        by = Turn{ -by.x, -by.y, -by.z, -by.w };
    const float size = std::sqrt(by.x * by.x + by.y * by.y + by.z * by.z);
    if (size < 1.0e-6f)
        return;
    const float part = share * 2.0f * std::atan2(size, by.w) * kDegree / size;
    const Point around = { by.x * part, by.y * part, by.z * part }, ahead = mapviews::directionOf(m_goes.yaw, m_goes.pitch);
    const float steep = m_goes.pitch / kDegree;
    const float yaw = dot(around, levelUp(m_goes.yaw, m_goes.pitch)) / (std::max)(0.5f, std::cos(steep));
    m_goes.roll += dot(around, ahead) - yaw * std::sin(steep);
    m_goes.pitch = within(m_goes.pitch - dot(around, levelRight(m_goes.yaw)), -50.0f, 70.0f);     // the ground alone says nothing
    m_goes.yaw = wrapped(m_goes.yaw + yaw);
}

void LastView::lies(const Moment& now, const Fall& fall, Manner manner, const Eye& eye, float seconds)
{
    const bool  whole = manner == Manner::Whole, still = manner == Manner::Still;
    const bool  water = m_cause == Cause::Water;
    const Stand head = now.known ? now.head : Stand{ m_view.at, m_head };

    // His head: how it turns since he fell, as much of that as the mod wants and nobody gets sick of.
    const float share = still ? 0.0f : (m_cause == Cause::Blast ? fall.blast : fall.fall) * (whole ? 1.0f : 0.5f) * (water ? 0.4f : 1.0f);
    turns(times(head.turn, back(m_head)), share);
    m_head = head.turn;
    Held        seen = m_goes;
    seen.roll = (whole ? kLean : 0.35f * kLean) * std::tanh(m_goes.roll / kLean);

    // He strikes the ground once his head no longer falls.
    const float speed = seconds > 0.0001f ? (head.at.y - m_high) / seconds : 0.0f;
    m_high = head.at.y;
    m_speed += (speed - m_speed) * soft(seconds, 0.03f);
    m_fastest = (std::min)(m_fastest, m_speed);
    if (m_landed < 0.0f && ((m_fastest < -1.0f && m_speed > 0.35f * m_fastest) || m_at > 1.8f))
    {
        m_landed = 0.0f;
        m_thud = within(-m_fastest / 5.0f, 0.0f, 1.0f);
    }
    else if (m_landed >= 0.0f)
        m_landed += seconds;
    m_rests = m_landed < 0.0f ? 0.0f : (std::min)(1.0f, m_landed / 0.9f);

    // Then his eyes find something to look at: neither the ground nor the sky alone.
    const float rest = eased(m_rests), side = seen.roll < 0.0f ? -1.0f : 1.0f;
    Held        lying = seen;
    lying.pitch = within(seen.pitch, 9.0f, 32.0f);
    lying.roll = still ? 0.0f : whole ? side * within(std::fabs(seen.roll), 16.0f, 34.0f) : within(seen.roll, -8.0f, 8.0f);
    seen.pitch += (lying.pitch - seen.pitch) * rest;
    seen.roll += (lying.roll - seen.roll) * rest;
    const float follows = soft(seconds, still ? 0.2f : 0.09f + 0.21f * rest);
    m_held.yaw = wrapped(m_held.yaw + wrapped(seen.yaw - m_held.yaw) * follows);
    m_held.pitch += (seen.pitch - m_held.pitch) * follows;
    m_held.roll += (seen.roll - m_held.roll) * follows;

    // The game reads the mouse thirty times a second. What it has read is spread evenly over the pictures until it does again, as it does with its own camera; a
    // little longer than that, or the view would stand still whenever the next reading comes late.
    m_since += seconds;
    if (now.looks)
    {
        m_gap += (within(m_since, 0.004f, 0.1f) - m_gap) * 0.25f;
        m_since = 0.0f;
        m_due = 1.2f * m_gap;
    }
    const float spread = m_due > seconds ? seconds / m_due : 1.0f;
    m_due -= seconds;
    for (int i = 0; i < 2; ++i)
    {
        const float most = i ? 0.7f * fall.look : fall.look;
        m_aims[i] = within(m_aims[i] + now.mouse[i], -most, most);
        m_looks[i] += (m_aims[i] - m_looks[i]) * spread;
    }

    Held held = m_held;
    held.yaw += m_looks[0] * rest;
    held.pitch = within(held.pitch + m_looks[1] * rest, -60.0f, 75.0f);
    float down = 0.0f;
    if (whole && !water)
    {
        // Thrown away from where it came from, quickly there and slowly back.
        const float throws = fall.kick * (0.35f + 0.65f * m_strength) * (m_at < 0.05f ? m_at / 0.05f : std::exp(-(m_at - 0.05f) / 0.22f));
        held.roll += throws * m_from[0] * (m_cause == Cause::Other ? 0.0f : 1.0f);
        held.pitch += 0.8f * throws * m_from[1] * (m_cause == Cause::Other ? 0.0f : 1.0f);
        if (m_landed >= 0.0f)
        {
            const float swings = m_thud * std::exp(-m_landed / 0.14f) * std::sin(44.0f * m_landed);
            held.pitch -= 5.0f * swings;
            held.roll += 2.5f * side * swings;
            down = 0.05f * swings;
        }
    }
    if (!still)
        held.pitch += 0.6f * rest * std::sin(1.5f * m_at);              // he breathes

    m_view.turn = turnOf(held);
    const Point eyes = { head.at.x, head.at.y + 0.05f - down, head.at.z };
    m_view.at = moved(m_view.at, sum(m_view.at, less(eyes, m_view.at), soft(seconds, still ? 0.12f : 0.035f + 0.1f * std::exp(-m_at / 0.12f))), eye);

    m_at += seconds;
    // The light goes with the time in which somebody can still help him.
    const float gone = within(1.0f - now.left / m_total, 0.0f, 1.0f);
    m_veil.dark = (std::max)(m_veil.dark, 0.01f * fall.fade * std::pow(gone, water ? 0.7f : 1.6f));
    m_veil.grey = 0.85f * m_veil.dark;
    m_veil.black = m_cause != Cause::Head || fall.head <= 0.0f ? 0.0f : within(1.0f - (m_at - fall.head) / 0.6f, 0.0f, 1.0f);
}

void LastView::dies(const Moment& now, const Fall& fall, Manner manner, const Eye& eye)
{
    const bool lay = m_state == Lies || m_state == Rises, sat = !lay && m_radius > 0.0f;
    if (!lay)
    {
        m_cause = now.cause;
        m_total = 0.0f;
    }
    m_state = sat ? Holds : Leaves;
    m_at = 0.0f;
    m_eyes = m_view.turn;
    m_body = now.body;
    m_black = kDips + kDark;
    m_skipped = false;
    m_blind = !lay && m_cause == Cause::Head && fall.head > 0.0f;
    if (m_blind)
        m_black = (std::max)(m_black, fall.head);

    const float yaw = heldOf(m_view.turn).yaw;
    if (m_radius > 0.0f)
    {
        // The whole of the vehicle, first from low down and then further back and higher.
        const float size = 2.0f * m_radius, far = size * (fall.distance > 0.0f ? fall.distance : kAway);
        const Point middle = { m_body.x, m_body.y + 0.35f * m_radius, m_body.z };
        float       best = -1.0f, turn = yaw;
        for (const float aside : { 0.0f, 35.0f, -35.0f, 80.0f, -80.0f, 130.0f, -130.0f, 180.0f })
        {
            const float back = free(middle, mapviews::directionOf(yaw + aside + 180.0f, 28.0f), far, eye);
            if (back > best + 0.25f * far)
            {
                best = back;
                turn = yaw + aside;
            }
        }
        m_start = sum(middle, mapviews::directionOf(turn + 180.0f, 9.0f), (std::min)(best, 1.15f * size));
        m_end = sum(middle, mapviews::directionOf(turn + 180.0f, 28.0f), best);
        m_over = sum(middle, mapviews::directionOf(turn + 180.0f, 14.0f), 0.8f * best);
        m_body = middle;
    }
    else
    {
        // Over him, as he lay; below a roof back from him instead, to the side where there is room.
        const float far = fall.distance > 0.0f ? fall.distance : kAbove;
        const Point chest = { m_body.x, m_body.y + 0.45f, m_body.z };
        float       best = free(chest, mapviews::directionOf(yaw + 180.0f, 68.0f), far, eye), turn = yaw, steep = 68.0f;
        if (best < 0.5f * far)
            for (const float high : { 40.0f, 22.0f })
                for (const float aside : { 0.0f, 40.0f, -40.0f, 80.0f, -80.0f, 125.0f, -125.0f, 180.0f })
                {
                    const float room = (std::min)(free(chest, mapviews::directionOf(yaw + aside + 180.0f, high), far, eye), 5.0f);
                    if (room > best + 0.4f)
                    {
                        best = room;
                        turn = yaw + aside;
                        steep = high;
                    }
                }
        m_end = sum(chest, mapviews::directionOf(turn + 180.0f, steep), best);
        m_start = sum(chest, mapviews::directionOf(yaw + 180.0f, 24.0f), (std::min)(best, free(chest, mapviews::directionOf(yaw + 180.0f, 24.0f), 1.9f, eye)));
        m_over = sum(chest, mapviews::directionOf(turn + 180.0f, 0.6f * steep), 0.75f * best);
        m_body = chest;
    }
    if (manner == Manner::Still)
        m_start = m_over = m_end;
}

Point LastView::way(float part) const
{
    const float a = (1.0f - part) * (1.0f - part), b = 2.0f * part * (1.0f - part), c = part * part;
    return Point{ a * m_start.x + b * m_over.x + c * m_end.x, a * m_start.y + b * m_over.y + c * m_end.y, a * m_start.z + b * m_over.z + c * m_end.z };
}

void LastView::goes(const Moment& now, const Fall& fall, Manner manner, const Eye& eye, float seconds)
{
    m_at += seconds;
    m_skipped = m_skipped || now.skips;     // the page need not wait; without one it goes on to its end
    if (m_state == Holds)
    {
        // He is thrown about in his seat, and that is the last of it.
        const float part = m_at / kSeat;
        if (manner == Manner::Whole)
        {
            Held held = heldOf(m_eyes);
            const float throws = 0.35f * fall.kick * (1.0f - 0.4f * part);
            held.roll += throws * std::sin(61.0f * m_at);
            held.pitch += throws * std::sin(47.0f * m_at + 0.6f);
            m_view.turn = turnOf(held);
        }
        m_veil.black = within((m_at - kSeat + kDips) / kDips, 0.0f, 1.0f);
        if (part < 1.0f)
            return;
        m_state = Leaves;
        m_at = m_black;
        m_veil.black = 1.0f;
    }
    if (m_at < m_black)
    {
        // Dark over what he saw last; a shot into the head has made it so at once.
        m_veil.black = m_blind ? 1.0f : (std::max)(m_veil.black, (std::min)(1.0f, m_at / kDips));
        return;
    }
    const float gone = m_at - m_black, part = manner == Manner::Still ? 1.0f : gone / fall.rise;
    m_veil.dark = m_veil.grey = 0.0f;
    m_veil.black = within(1.0f - gone / kClears, 0.0f, 1.0f);
    // What has come in between meanwhile, a vehicle or a door, brings it nearer to him.
    const Point to = way(eased(part)), out = less(to, m_body);
    const float far = length(out);
    const Point one = far > 0.01f ? Point{ out.x / far, out.y / far, out.z / far } : Point{ 0.0f, 1.0f, 0.0f };
    m_view.at = sum(m_body, one, free(m_body, one, far, eye));
    m_view.turn = at(m_view.at, m_body, heldOf(m_view.turn).yaw);
    if (part >= 1.0f)
        m_state = Stays;
}

bool LastView::step(const Moment& now, const Fall& fall, Manner manner, const Eye& eye, float seconds, Stand& view)
{
    if (now.alive && now.down && now.known)
    {
        if (m_state != Lies)
        {
            if (m_state != Rises)
                m_view = m_lived ? m_view : now.eyes;
            begins(now);
        }
        lies(now, fall, manner, eye, seconds);
    }
    else if (now.alive && !now.down)
    {
        if (m_state == Lies)
        {
            m_state = Rises;
            m_at = 0.0f;
            m_lay = m_view;
        }
        if (m_state == Rises && (m_at += seconds) < fall.revive && manner != Manner::Still)
        {
            const float part = eased(m_at / fall.revive);
            m_view.at = sum(m_lay.at, less(now.eyes.at, m_lay.at), part);
            m_view.turn = between(m_lay.turn, now.eyes.turn, part);
            m_veil.dark = (std::max)(0.0f, m_veil.dark - seconds / 0.35f);
            m_veil.grey = 0.85f * m_veil.dark;
            m_veil.black = 0.0f;
            view = m_view;
            return true;
        }
        m_state = Lives;
        m_veil = Veil();
        m_view = now.eyes;
        m_body = now.body;
        m_radius = now.radius;
        m_lived = true;
        return false;
    }
    else if (!now.alive)
    {
        if (now.flies && m_state != Lives)
            m_state = Gone;
        else if (m_state == Lives && m_lived && !now.flies)
            dies(now, fall, manner, eye);
        else if (m_state == Lies || m_state == Rises)
            dies(now, fall, manner, eye);
        if (m_state == Holds || m_state == Leaves)
            goes(now, fall, manner, eye, seconds);
        if (m_state == Lives || m_state == Gone)
        {
            m_state = Gone;
            m_lived = false;
            m_veil = Veil();
            return false;
        }
    }
    else
        return false;
    view = m_view;
    return true;
}

} // namespace feel
} // namespace hfe
} // namespace dice

// [CHOSEN, not recovered] docs/retail-fixes.md: Weapons say what bots use them for.
// Who may throw, shoot or move when. Plain arithmetic, tested by Code/Tests/gadget_rules.cpp.

#ifndef AI_AIDLL_AI_AIBOT_GADGETRULES_H
#define AI_AIDLL_AI_AIBOT_GADGETRULES_H

#include <cmath>
#include <cstddef>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {
namespace gadget {

const double kTooLong = 8.0;        // a bot that has not thrown after this long gives up
const double kPause = 30.0;         // and does not try again for this long
const double kClaimHeld = 4.0;      // a bot about to throw keeps the others from it
const float kSamePlace = 15.0f;     // metres
// Smoke to get forward. `held`: his squad is under fire; metres to what it is after, and to the one who shoots.
inline bool smokesForward(bool held, float toGo, float toFoe) { return held && toGo > 18.0f && toFoe >= 25.0f && toFoe < 120.0f; }
const double kCloudTime = 35.0;     // how long a smoke grenade counts as a cloud
const int kCloudsPerTeam = 2;

struct Throw
{
    int side, squad;
    unsigned int bot;
    float x, z;
    double time;
};

// The throws of all bots, and who is about to throw. Game time starts again with each map, so times
// ahead of the clock are old.
class ThrowBook
{
public:
    // Why this bot may not throw there now, or null. A delay of 0 does not ask.
    const char* refuses(double now, unsigned int bot, int side, int squad, float x, float z,
                        float delay, float squadDelay, float targetDelay)
    {
        tidy(now);
        if (m_pause.count(bot))
            return "gave up";
        const std::map<unsigned int, Claim>::iterator own = m_claims.find(bot);
        if (own != m_claims.end() && now - own->second.since > kTooLong)
        {
            giveUp(now, bot);
            return "took too long";
        }
        for (std::size_t i = 0; i < m_throws.size(); ++i)
        {
            const Throw& t = m_throws[i];
            if (t.bot == bot && now - t.time < delay)
                return "just threw one";
            if (t.side != side)
                continue;
            if (t.squad == squad && now - t.time < squadDelay)
                return "the squad just threw one";
            if (near(t.x, t.z, x, z) && now - t.time < targetDelay)
                return "one just went there";
        }
        for (std::map<unsigned int, Claim>::const_iterator it = m_claims.begin(); it != m_claims.end(); ++it)
        {
            const Throw& t = it->second.at;
            if (it->first == bot || t.side != side)
                continue;
            if (t.squad == squad && squadDelay > 0.0f)
                return "another of the squad throws";
            if (near(t.x, t.z, x, z) && targetDelay > 0.0f)
                return "another bot throws there";
        }
        return 0;
    }
    void claim(double now, unsigned int bot, int side, int squad, float x, float z)
    {
        const std::map<unsigned int, Claim>::iterator own = m_claims.find(bot);
        Claim claim;
        claim.since = own != m_claims.end() ? own->second.since : now;
        const Throw at = {side, squad, bot, x, z, now};
        claim.at = at;
        m_claims[bot] = claim;
    }
    // The grenade left the hand. It went where the claim says, else to x, z.
    Throw threw(double now, unsigned int bot, int side, int squad, float x, float z)
    {
        tidy(now);
        Throw t = {side, squad, bot, x, z, now};
        const std::map<unsigned int, Claim>::iterator own = m_claims.find(bot);
        if (own != m_claims.end())
        {
            t.x = own->second.at.x;
            t.z = own->second.at.z;
            m_claims.erase(own);
        }
        m_throws.push_back(t);
        return t;
    }
    void giveUp(double now, unsigned int bot)
    {
        m_claims.erase(bot);
        m_pause[bot] = now + kPause;
    }
    // How many this side threw, or is about to, within the last `seconds`.
    int recent(double now, unsigned int bot, int side, double seconds)
    {
        tidy(now);
        int count = 0;
        for (std::size_t i = 0; i < m_throws.size(); ++i)
            count += m_throws[i].side == side && now - m_throws[i].time < seconds;
        for (std::map<unsigned int, Claim>::const_iterator it = m_claims.begin(); it != m_claims.end(); ++it)
            count += it->first != bot && it->second.at.side == side;
        return count;
    }

private:
    struct Claim { double since; Throw at; };
    static bool near(float ax, float az, float bx, float bz)
    {
        return (ax - bx) * (ax - bx) + (az - bz) * (az - bz) < kSamePlace * kSamePlace;
    }
    void tidy(double now)
    {
        for (std::size_t i = 0; i < m_throws.size();)
        {
            if (m_throws[i].time > now + 1.0 || now - m_throws[i].time > 600.0)
                m_throws.erase(m_throws.begin() + i);
            else
                ++i;
        }
        for (std::map<unsigned int, Claim>::iterator it = m_claims.begin(); it != m_claims.end();)
        {
            const double age = now - it->second.at.time;
            if (age > kClaimHeld || age < -1.0)
                m_claims.erase(it++);
            else
                ++it;
        }
        for (std::map<unsigned int, double>::iterator it = m_pause.begin(); it != m_pause.end();)
        {
            if (now >= it->second || it->second - now > kPause + 1.0)
                m_pause.erase(it++);
            else
                ++it;
        }
    }
    std::vector<Throw> m_throws;
    std::map<unsigned int, Claim> m_claims;
    std::map<unsigned int, double> m_pause;
};

// Which bots have an antitank weapon on which vehicle.
class ShooterBook
{
public:
    int others(double now, unsigned int bot, int side, unsigned int target) const
    {
        int count = 0;
        for (std::map<unsigned int, Aim>::const_iterator it = m_aims.begin(); it != m_aims.end(); ++it)
            count += it->first != bot && it->second.side == side && it->second.target == target
                     && now - it->second.time < 5.0 && it->second.time <= now;
        return count;
    }
    void aims(double now, unsigned int bot, int side, unsigned int target)
    {
        const Aim aim = {side, target, now};
        m_aims[bot] = aim;
    }

private:
    struct Aim { int side; unsigned int target; double time; };
    std::map<unsigned int, Aim> m_aims;
};

// How much ammunition a soldier has left, for who looks for somebody to supply: the product of the parts of all
// weapons, as in retail, but one empty weapon no longer hides him. `kEmptyLeft` keeps the scores finite.
const float kEmptyLeft = 0.1f;
inline float ammoLeft(float product, bool soldier)
{
    return soldier && product >= 0.0f && product < kEmptyLeft ? kEmptyLeft : product;
}

// A weapon the supplies do not fill stays empty. After `kSupplyTime` next to such a soldier the bot does
// something else for `kSupplyPause`.
const double kSupplyTime = 20.0;
const double kSupplyPause = 60.0;
class SupplyBook
{
public:
    // For a soldier with an empty weapon; `serving` while the bot stands next to him to supply him.
    bool useless(double now, unsigned int bot, unsigned int soldier, bool serving)
    {
        Try& t = m_tries[bot];
        if (t.soldier == soldier && now < t.until && t.until - now <= kSupplyPause)
            return true;
        if (!serving)
            return false;
        if (t.soldier != soldier || now - t.seen > 3.0 || now < t.seen)
            t.since = now;
        t.soldier = soldier;
        t.seen = now;
        t.until = now - t.since > kSupplyTime ? now + kSupplyPause : 0.0;
        return now < t.until;
    }

private:
    struct Try { unsigned int soldier = 0xFFFFFFFFu; double since = 0.0, seen = 0.0, until = 0.0; };
    std::map<unsigned int, Try> m_tries;
};

// The cosine of the angle between where a vehicle points and where the bot is: 1 in front, -1 behind.
inline float frontCosine(float faceX, float faceZ, float vehicleX, float vehicleZ, float botX, float botZ)
{
    const float dx = botX - vehicleX, dz = botZ - vehicleZ;
    const float length = std::sqrt((faceX * faceX + faceZ * faceZ) * (dx * dx + dz * dz));
    return length > 0.0001f ? (faceX * dx + faceZ * dz) / length : 1.0f;
}
// Worth going round: the bot looks at the front, within 60 degrees.
inline bool facesFront(float cosine) { return cosine > 0.5f; }
// Side or rear: more than 70 degrees off the front.
inline bool seesSide(float cosine) { return cosine < 0.34f; }

// `metres` from one point towards another, at most half way.
inline void towards(float fromX, float fromZ, float toX, float toZ, float metres, float& x, float& z)
{
    const float dx = toX - fromX, dz = toZ - fromZ;
    const float length = std::sqrt(dx * dx + dz * dz);
    const float part = length > 0.001f ? (metres < length * 0.5f ? metres / length : 0.5f) : 0.0f;
    x = fromX + dx * part;
    z = fromZ + dz * part;
}

} // namespace gadget
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOT_GADGETRULES_H

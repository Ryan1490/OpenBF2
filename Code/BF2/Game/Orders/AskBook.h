// [CHOSEN, not recovered] docs/squads.md, "What he asks for". What a leader has asked his commander for, and what has become of it. He has that from the words of the
// server (Refusal of Game/Command/CommandLink.h), from the radio of a commander who is a player on any server, and from the request of the game that is gone.
// No engine in it: Code/Tests/ask_book.cpp.
#ifndef GAME_ORDERS_ASKBOOK_H
#define GAME_ORDERS_ASKBOOK_H

#include <map>
#include <string>

namespace dice {
namespace hfe {
namespace orders {

enum AskStand { AskNone, AskWaits, AskPromised, AskComes, AskRefused };

struct AskTold
{
    AskStand    stand = AskNone;
    double      since = 0.0;                // seconds: since he has asked, or since the answer came
    std::string place, why;                 // place: as he knows it; why: a word of the refusals, empty: the commander has only said no
    double      x = 0.0, z = 0.0;
};

// Why not, as a text of the pages: with a word of its own where the asset has one. Empty: the commander has only said no.
inline std::string whyText(const std::string& what, const std::string& why)
{
    static const char* const kSaid[] = { "allies", "base", "busy", "cooldown", "destroyed", "empty", "enemies", "few", "flag", "nobody", "none", "off", "old", "place", "post", "range", "rank",
                                         "rate", "sky", "there" };
    if (why.empty() || why == "chief")
        return std::string();
    const bool stands = why == "cooldown" ? what == "artillery" : why == "destroyed" && (what == "artillery" || what == "drone" || what == "scan");
    for (const char* const one : kSaid)
        if (why == one)
            return "ask.why." + why + (stands ? "." + what : std::string());
    return "ask.why.other";
}

class AskBook
{
public:
    double waits = 60.0, promised = 240.0, comes = 20.0, refused = 20.0;       // so many seconds each of them is told

    void clear() { m_all.clear(); }

    void asks(const std::string& what, const std::string& place, double x, double z, double now)
    {
        One& one = m_all[what];
        one = One();
        one.told.place = place;
        one.told.x = x;
        one.told.z = z;
        turns(one, AskWaits, now);
    }
    // The answer: "soon" it is his as soon as it is ready, "comes" it is on its way, else why not. What nobody has asked for here he may have asked for by the rose.
    void answers(const std::string& what, const std::string& why, double now)
    {
        One& one = m_all[what];
        // The word of the server says why, and the voice of the commander that comes with it says no more than no.
        const bool plain = why.empty() && one.told.stand == AskRefused && !one.told.why.empty() && now - one.at < 5.0;
        if (plain || (why == "soon" && one.told.stand == AskPromised))
            return;
        one.told.why = why == "soon" || why == "comes" ? std::string() : why;
        turns(one, why == "soon" ? AskPromised : why == "comes" ? AskComes : AskRefused, now);
    }
    // The request of the game is off the map, and he has heard nothing: used says whether the commander has used one since.
    void gone(const std::string& what, bool used, double now)
    {
        const std::map<std::string, One>::iterator at = m_all.find(what);
        if (at == m_all.end() || (at->second.told.stand != AskWaits && at->second.told.stand != AskPromised))
            return;
        if (at->second.gone < 0.0)
            at->second.gone = now;
        if (used)
            turns(at->second, AskComes, now);
        else if (now - at->second.gone > 3.0)   // the answer may be on its way
            m_all.erase(at);
    }
    void stays(const std::string& what)
    {
        const std::map<std::string, One>::iterator at = m_all.find(what);
        if (at != m_all.end())
            at->second.gone = -1.0;
    }
    AskTold of(const std::string& what, double now) const
    {
        const std::map<std::string, One>::const_iterator at = m_all.find(what);
        if (at == m_all.end())
            return AskTold();
        AskTold told = at->second.told;
        told.since = now - at->second.at;
        const double lasts = told.stand == AskWaits ? waits : told.stand == AskPromised ? promised : told.stand == AskComes ? comes : refused;
        return told.stand == AskNone || told.since < 0.0 || told.since > lasts ? AskTold() : told;
    }
    std::map<std::string, AskTold> all(double now) const
    {
        std::map<std::string, AskTold> said;
        for (const std::pair<const std::string, One>& one : m_all)
            if (of(one.first, now).stand != AskNone)
                said[one.first] = of(one.first, now);
        return said;
    }

private:
    struct One
    {
        AskTold told;
        double  at = 0.0, gone = -1.0;
    };
    static void turns(One& one, AskStand stand, double now)
    {
        one.told.stand = stand;
        one.at = now;
        one.gone = -1.0;
    }

    std::map<std::string, One> m_all;       // by the name of the asset
};

} // namespace orders
} // namespace hfe
} // namespace dice

#endif

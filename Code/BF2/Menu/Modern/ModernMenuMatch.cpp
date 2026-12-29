// [CHOSEN, not recovered] See ModernMenuMatch.h.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuMatch.h"

#include <algorithm>
#include <cstdio>

namespace modernmenu {

void MatchBar::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownHold>())
    {
        one.RegisterMember("name", &ShownHold::name);
        one.RegisterMember("classes", &ShownHold::classes);
    }
    model.RegisterArray<std::vector<ShownHold>>();
    model.Bind("matchOn", &m_on);
    model.Bind("matchHolds", &m_holds);
    model.Bind("matchBanner1", &m_banner[0]);
    model.Bind("matchBanner2", &m_banner[1]);
    model.Bind("matchTickets1", &m_tickets[0]);
    model.Bind("matchTickets2", &m_tickets[1]);
    model.Bind("matchPart1", &m_part[0]);
    model.Bind("matchPart2", &m_part[1]);
    model.Bind("matchLow1", &m_low[0]);
    model.Bind("matchLow2", &m_low[1]);
}

void MatchBar::show(Rml::DataModelHandle& model, const SpawnScreen* now)
{
    const MapCard* const card = now ? now->card.get() : nullptr;
    put(model, m_on, card && (card->tickets[0] > 0 || card->tickets[1] > 0), "matchOn");
    if (!m_on)
        return;
    if (m_level != card->title)
    {
        m_level = card->title;
        m_most = 1;
    }
    m_most = std::max(m_most, std::max(card->tickets[0], card->tickets[1]));
    const int mine = now->side == 2 ? 2 : 1;
    static const char* const kNames[][4] = { { "matchBanner1", "matchTickets1", "matchPart1", "matchLow1" }, { "matchBanner2", "matchTickets2", "matchPart2", "matchLow2" } };
    for (int i = 0; i < 2; ++i)
    {
        const int team = (i ? 3 - mine : mine) - 1, left = std::max(0, card->tickets[team]);
        char part[16];
        std::snprintf(part, sizeof part, "%.1f%%", 100.0 * left / m_most);
        put(model, m_banner[i], card->banner[team].empty() ? Rml::String("none") : "image( \"" + card->banner[team] + "\" cover center center )", kNames[i][0]);
        put(model, m_tickets[i], Rml::String(std::to_string(left)), kNames[i][1]);
        put(model, m_part[i], Rml::String(part), kNames[i][2]);
        put(model, m_low[i], left * 5 <= m_most, kNames[i][3]);
    }
    std::vector<const CardFlag*> flags;
    for (const CardFlag& flag : card->flags)
        flags.push_back(&flag);
    std::stable_sort(flags.begin(), flags.end(), [mine](const CardFlag* a, const CardFlag* b) { return rankOf(*a, mine) < rankOf(*b, mine); });
    std::vector<ShownHold> holds;
    std::vector<std::string> told;
    for (const CardFlag* const flag : flags)
    {
        ShownHold one;
        one.name = flag->name;
        one.classes = std::string("matchPoint") + (flag->team == mine ? " own" : flag->team ? " foe" : " free") + (flag->base ? " base" : "")
                    + (flag->state == CardFlag::Lost ? " lost" : flag->state == CardFlag::Won ? " won" : "");
        told.push_back(one.name + "|" + one.classes);
        holds.push_back(one);
    }
    if (told != m_told)
    {
        m_told.swap(told);
        m_holds.swap(holds);
        model.DirtyVariable("matchHolds");
    }
}

} // namespace modernmenu
#endif

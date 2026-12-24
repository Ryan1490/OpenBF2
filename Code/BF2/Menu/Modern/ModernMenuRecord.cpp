// [CHOSEN, not recovered] See ModernMenuRecord.h and docs/records.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuRecord.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cstdio>

namespace modernmenu {

namespace {

Rml::String percent(double part)
{
    char text[24];
    std::snprintf(text, sizeof text, "%.1f%%", 100.0 * std::max(0.0, std::min(1.0, part)));
    return text;
}

std::string minutes(int seconds)            // "1:05"
{
    char text[24];
    std::snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

} // anonymous namespace

void RecordBlock::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownRecord>())
    {
        one.RegisterMember("name", &ShownRecord::name);
        one.RegisterMember("value", &ShownRecord::value);
        one.RegisterMember("part", &ShownRecord::part);
        one.RegisterMember("mean", &ShownRecord::mean);
        one.RegisterMember("tone", &ShownRecord::tone);
    }
    model.RegisterArray<std::vector<ShownRecord>>();
    model.Bind("recOn", &m_on);
    model.Bind("recAbout", &m_about);
    model.Bind("recDeeds", &m_deeds);
    model.Bind("recLoads", &m_loads);
    model.Bind("recWeapons", &m_weapons);
    model.Bind("recMoments", &m_moments);
}

void RecordBlock::show(Rml::DataModelHandle& model, int player)
{
    const unsigned int number = m_game.recordLook(player);
    if (player == m_player && number == m_number)
        return;
    m_player = player;
    m_number = number;
    m_now = player < 0 ? RecordScreen() : m_game.record();
    fill(model);
}

void RecordBlock::fill(Rml::DataModelHandle& model)
{
    m_deeds.clear();
    m_loads.clear();
    m_weapons.clear();
    m_moments.clear();
    m_on = m_now.there && m_now.player == m_player;
    if (m_on)
    {
        m_about = m_now.lives < 0 ? m_text("record.dead") : filled(m_text("record.lives"), "#", minutes(m_now.lives));
        if (m_now.lives >= 0 && m_now.underFire >= 0 && m_now.underFire < 8)
            m_about = m_text("record.underFire");
        for (const RecordDeed& deed : m_now.deeds)
        {
            ShownRecord one;
            one.name = m_text("record.deed." + deed.name);
            one.value = std::to_string(deed.count);
            const double most = std::max({ 4.0, 2.0 * deed.usual, 1.15 * deed.count });     // a bar that is full says nothing
            one.part = percent(deed.count / most);
            one.mean = percent(deed.usual / most);
            one.tone = deed.name == "ownSide" && deed.count > 0 ? 2 : 0;
            m_deeds.push_back(one);
        }
        if (m_now.lives >= 0)
        {
            ShownRecord one;
            one.name = m_text("squad.health");
            one.value = std::to_string(m_now.health) + " %";
            one.part = percent(m_now.health / 100.0);
            one.tone = m_now.health < 35 ? 2 : m_now.health < 70 ? 3 : 1;
            m_loads.push_back(one);
            if (m_now.breath >= 0)
            {
                one.name = m_text("record.breath");
                one.value = std::to_string(m_now.breath) + " %";
                one.part = percent(m_now.breath / 100.0);
                one.tone = m_now.breath < 25 ? 2 : m_now.breath < 60 ? 3 : 1;
                m_loads.push_back(one);
            }
            for (const RecordLoad& load : m_now.loads)
            {
                one.name = load.name;
                one.value = load.more > 0 ? std::to_string(load.rounds) + " + " + std::to_string(load.more) : std::to_string(load.rounds);
                const double left = static_cast<double>(load.more + (load.rounds > 0 ? 1 : 0)) / std::max(1, load.whole);
                one.part = percent(left);
                one.tone = left < 0.25 ? 2 : left < 0.5 ? 3 : 1;
                m_loads.push_back(one);
            }
        }
        for (const RecordWeapon& weapon : m_now.weapons)
        {
            ShownRecord one;
            one.name = weapon.name;
            const auto add = [&one](const std::string& what) { one.value += (one.value.empty() ? "" : " \xC2\xB7 ") + what; };
            if (weapon.shots > 0)
            {
                add(filled(m_text(weapon.shots == 1 ? "record.shot1" : "record.shots"), "#", std::to_string(weapon.shots)));
                add(std::to_string(std::min(100, static_cast<int>(100.0 * weapon.hits / weapon.shots + 0.5))) + " %");
            }
            else if (weapon.hits > 0)
                add(filled(m_text(weapon.hits == 1 ? "record.hit1" : "record.hits"), "#", std::to_string(weapon.hits)));
            if (weapon.kills > 0)
                add(filled(m_text(weapon.kills == 1 ? "record.kill1" : "record.kills"), "#", std::to_string(weapon.kills)));
            if (weapon.metres > 0.5)
                add(std::to_string(static_cast<int>(weapon.metres + 0.5)) + " m");
            m_weapons.push_back(one);
        }
        for (const RecordMoment& moment : m_now.moments)
        {
            ShownRecord one;
            one.value = minutes(moment.ago);
            one.name = filled(filled(filled(textOr(m_text, "record.moment." + moment.what + (moment.with.empty() && (moment.what == "kill" || moment.what == "death" || moment.what == "wreck") ? "Plain"
                              : moment.who.empty() && moment.what == "spawn" ? "Plain" : "")), "#1", moment.who), "#2", moment.with), "#3", std::to_string(moment.amount));
            one.tone = moment.what == "kill" || moment.what == "wreck" || moment.what == "flag" || moment.what == "revive" ? 1 : moment.what == "death" || moment.what == "wound" || moment.what == "ownSide" ? 2 : 0;
            m_moments.push_back(one);
            if (static_cast<int>(m_moments.size()) >= dice::hfe::pages::contents().whole("record.moments"))
                break;
        }
    }
    for (const char* const name : { "recOn", "recAbout", "recDeeds", "recLoads", "recWeapons", "recMoments" })
        model.DirtyVariable(name);
}

} // namespace modernmenu
#endif // BF2_MODERN_MENU_UI

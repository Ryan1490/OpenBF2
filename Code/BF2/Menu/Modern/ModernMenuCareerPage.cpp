// [CHOSEN, not recovered] See ModernMenuCareerPage.h and docs/career.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCareerPage.h"
#include "ModernMenuArsenal.h"
#include "ModernMenuWords.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {

namespace arsenal = dice::hfe::arsenal;

namespace {

const std::size_t kPath = 10;               // ranks beside each other
const double kAsks = 5.0;                   // seconds that a question stands

Rml::String image(const std::string& file) { return file.empty() ? Rml::String("none") : "image( \"" + file + "\" contain center center )"; }

Rml::String percent(double part)
{
    char text[24];
    std::snprintf(text, sizeof text, "%.1f%%", 100.0 * std::max(0.0, std::min(1.0, part)));
    return text;
}

double clock() { return Rml::GetSystemInterface()->GetElapsedTime(); }

} // anonymous namespace

void CareerPage::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownRank>())
    {
        one.RegisterMember("name", &ShownRank::name);
        one.RegisterMember("picture", &ShownRank::picture);
        one.RegisterMember("points", &ShownRank::points);
        one.RegisterMember("note", &ShownRank::note);
        one.RegisterMember("has", &ShownRank::has);
        one.RegisterMember("now", &ShownRank::now);
        one.RegisterMember("asks", &ShownRank::asks);
    }
    model.RegisterArray<std::vector<ShownRank>>();
    if (auto one = model.RegisterStruct<ShownCareerRow>())
    {
        one.RegisterMember("name", &ShownCareerRow::name);
        one.RegisterMember("picture", &ShownCareerRow::picture);
        one.RegisterMember("value", &ShownCareerRow::value);
        one.RegisterMember("note", &ShownCareerRow::note);
        one.RegisterMember("part", &ShownCareerRow::part);
        one.RegisterMember("has", &ShownCareerRow::has);
        one.RegisterMember("chosen", &ShownCareerRow::chosen);
        one.RegisterMember("asks", &ShownCareerRow::asks);
        one.RegisterMember("bare", &ShownCareerRow::bare);
        one.RegisterMember("better", &ShownCareerRow::better);
    }
    model.RegisterArray<std::vector<ShownCareerRow>>();
    if (auto one = model.RegisterStruct<ShownAwardBox>())
    {
        one.RegisterMember("name", &ShownAwardBox::name);
        one.RegisterMember("picture", &ShownAwardBox::picture);
        one.RegisterMember("part", &ShownAwardBox::part);
        one.RegisterMember("at", &ShownAwardBox::at);
        one.RegisterMember("one", &ShownAwardBox::one);
        one.RegisterMember("two", &ShownAwardBox::two);
        one.RegisterMember("three", &ShownAwardBox::three);
        one.RegisterMember("has", &ShownAwardBox::has);
        one.RegisterMember("chosen", &ShownAwardBox::chosen);
        one.RegisterMember("bare", &ShownAwardBox::bare);
    }
    model.RegisterArray<std::vector<ShownAwardBox>>();

    model.Bind("careerThere", &m_shownThere);
    model.Bind("careerTab", &m_tab);
    model.Bind("careerPicture", &m_picture);
    model.Bind("careerName", &m_name);
    model.Bind("careerPoints", &m_points);
    model.Bind("careerLine", &m_line);
    model.Bind("careerPart", &m_part);
    model.Bind("careerFrom", &m_from);
    model.Bind("careerTo", &m_to);
    model.Bind("careerLeft", &m_left);
    model.Bind("careerNext", &m_next);
    model.Bind("careerNextName", &m_nextName);
    model.Bind("careerNextOpens", &m_nextOpens);
    model.Bind("careerToOpen", &m_toOpen);
    model.Bind("careerToOpenShort", &m_toOpenShort);
    model.Bind("careerLastTitle", &m_lastTitle);
    model.Bind("careerLastPoints", &m_lastPoints);
    model.Bind("careerOrder", &m_order);
    model.Bind("careerFacts", &m_facts);
    model.Bind("careerOpenName", &m_openName);
    model.Bind("careerOpenNote", &m_openNote);
    model.Bind("careerFitsOf", &m_fitsOf);
    model.Bind("careerSummary", &m_summary);
    model.Bind("careerAwardName", &m_awardName);
    model.Bind("careerAwardPicture", &m_awardPicture);
    model.Bind("careerAwardSince", &m_awardSince);
    model.Bind("careerAwardAbout", &m_awardAbout);
    model.Bind("careerMayOpen", &m_mayOpen);
    model.Bind("careerAsksOpen", &m_asksOpen);
    model.Bind("careerAsksForget", &m_asksForget);
    model.Bind("careerNoWeapons", &m_noWeapons);
    model.Bind("careerOpensAll", &m_opensAll);
    model.Bind("careerAwardHas", &m_awardHas);
    model.Bind("careerRanks", &m_ranks);
    model.Bind("careerLast", &m_last);
    model.Bind("careerSoon", &m_soon);
    model.Bind("careerClasses", &m_classes);
    model.Bind("careerGuns", &m_guns);
    model.Bind("careerRows", &m_rows);
    model.Bind("careerFits", &m_fits);
    model.Bind("careerLevels", &m_levels);
    model.Bind("careerNumbers", &m_numbers);
    model.Bind("careerWeapons", &m_weapons);
    model.Bind("careerCounts", &m_counts);
    model.Bind("careerBadges", &m_badges);
    model.Bind("careerMedals", &m_medals);
    model.Bind("careerRibbons", &m_ribbons);

    const auto on = [&model, this](const char* name, std::function<void(int)> does) {
        model.BindEventCallback(name, [this, does](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
            does(told.empty() ? 0 : told[0].Get<int>());
            m_dirty = true;
        });
    };
    on("careerTurn", [this](int tab) { m_tab = std::max(0, std::min(3, tab)); m_asked = 0; });
    on("careerClass", [this](int place) { m_class = place; m_gun = -1; m_asked = 0; });
    on("careerGun", [this](int place) { m_gun = place; m_asked = 0; });
    on("careerAward", [this](int place) { m_award = place; });
    on("careerOpenGun", [this](int) {
        const bool sure = m_asked == 1 && clock() < m_until;
        if (sure)
            m_game.careerOpen(m_class);
        m_asked = sure ? 0 : 1;
        m_until = clock() + kAsks;
    });
    on("careerForget", [this](int) {
        const bool sure = m_asked == 2 && clock() < m_until;
        if (sure)
            m_game.forgetCareer();
        m_asked = sure ? 0 : 2;
        m_until = clock() + kAsks;
    });
}

void CareerPage::opened()
{
    m_tab = 0;
    m_asked = 0;
    m_class = m_gun = m_award = -1;
    m_dirty = true;
}

bool CareerPage::refresh(Rml::DataModelHandle& model, const Rml::String& player)
{
    if (m_asked && clock() >= m_until)
        m_asked = 0, m_dirty = true;
    const unsigned version = m_game.careerVersion();
    const std::string language = m_text("career.title") + m_text("career.points");
    if (!m_dirty && version == m_version && language == m_language && player == m_player)
        return m_shownThere;
    if (version != m_version || language != m_language || player != m_player || !version)
        m_now = m_game.career();
    m_version = version;
    m_language = language;
    m_player = player;
    m_dirty = false;
    fill(model, player);
    return m_shownThere;
}

std::string CareerPage::grouped(long number) const
{
    std::string digits = std::to_string(number);
    for (int at = static_cast<int>(digits.size()) - 3; at > (number < 0 ? 1 : 0); at -= 3)
        digits.insert(at, m_text("menu.thousands"));
    return digits;
}

std::string CareerPage::number(double value, int places) const
{
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", places, value);
    std::string told = text;
    const std::size_t point = told.find('.');
    return point == std::string::npos ? told : told.replace(point, 1, m_text("ui.decimal"));
}

std::string CareerPage::lasts(long seconds) const
{
    if (seconds < 2 * 3600)
        return std::to_string(seconds / 60) + " min";
    return number(seconds / 3600.0, seconds % 3600 < 360 || seconds >= 100 * 3600 ? 0 : 1) + " h";
}

std::string CareerPage::named(const CareerAward& award) const
{
    const std::string key = "award." + std::to_string(award.id), own = m_text(key);
    return own == key || own.empty() ? award.levels.empty() ? std::string() : award.levels[0].name : own;
}

std::string CareerPage::asks(const CareerNeed& need) const
{
    if (need.badges)
        return m_text("need.badges" + std::to_string(need.badges));
    const std::string key = "count." + need.count, single = m_text(key + ".1");
    const std::string what = need.least == 1 && single != key + ".1" && !single.empty() ? single : filled(m_text(key), "#", need.time ? lasts(need.least) : grouped(need.least));
    return filled(m_text(need.round ? "need.round" : "need.all"), "#", what);
}

std::string CareerPage::stands(const CareerNeed& need) const
{
    const auto told = [&](long value) { return need.time ? lasts(value) : grouped(value); };
    return filled(filled(m_text(need.round ? "need.best" : "need.now"), "#1", told(std::min(need.now, need.least))), "#2", told(need.least));
}

std::string CareerPage::dayOf(int day) const
{
    if (day <= 0)
        return std::string();
    char text[16];
    std::string told = m_text("career.day");
    std::snprintf(text, sizeof text, "%02d", day % 100);
    told = filled(told, "#d", text);
    std::snprintf(text, sizeof text, "%02d", day / 100 % 100);
    told = filled(told, "#m", text);
    return filled(told, "#y", std::to_string(day / 10000));
}

std::string CareerPage::since(const CareerLevel& level) const
{
    const std::string day = dayOf(level.day);
    return level.place.empty() ? filled(m_text("career.sinceDay"), "#1", day) : filled(filled(m_text("career.since"), "#1", day), "#2", level.place);
}

const CareerNeed* CareerPage::furthest(const CareerLevel& level) const
{
    const CareerNeed* worst = 0;
    for (const CareerNeed& need : level.needs)
        if (!worst || need.part < worst->part)
            worst = &need;
    return worst;
}

const CareerGun* CareerPage::gun() const
{
    if (m_class < 0 || m_class >= static_cast<int>(m_now.classes.size()))
        return 0;
    const std::vector<CareerGun>& guns = m_now.classes[m_class].guns;
    return m_gun >= 0 && m_gun < static_cast<int>(guns.size()) ? &guns[m_gun] : 0;
}

void CareerPage::fillAwards()
{
    m_badges.clear();
    m_medals.clear();
    m_ribbons.clear();
    m_levels.clear();
    int has[3] = {}, all[3] = {};
    if (m_award < 0 || m_award >= static_cast<int>(m_now.awards.size()))     // the one that he is nearest to, else his first
        m_award = !m_now.soon.empty() ? m_now.soon[0].first : 0;
    for (std::size_t i = 0; i < m_now.awards.size(); ++i)
    {
        const CareerAward& award = m_now.awards[i];
        const int levels = static_cast<int>(award.levels.size());
        if (!levels || award.kind < 0 || award.kind > 2)
            continue;
        ShownAwardBox one;
        one.at = static_cast<int>(i);
        one.name = named(award);
        one.has = award.has > 0;
        one.one = award.has > 0;
        one.two = award.has > 1;
        one.three = award.has > 2;
        one.chosen = one.at == m_award;
        const std::string& picture = award.levels[std::max(0, award.has - 1)].picture;
        one.picture = image(picture);
        one.bare = picture.empty();
        const CareerNeed* const need = award.has < levels ? furthest(award.levels[award.has]) : 0;
        one.part = percent(award.has >= levels ? 1.0 : need ? need->part : 0.0);
        (award.kind == 0 ? m_badges : award.kind == 1 ? m_medals : m_ribbons).push_back(one);
        has[award.kind] += award.has;
        all[award.kind] += levels;
    }
    std::string told = m_text("career.summary");
    for (int kind = 0; kind < 3; ++kind)
        told = filled(filled(told, "#", std::to_string(has[kind])), "#", std::to_string(all[kind]));
    m_summary = told;

    m_awardName = m_awardSince = m_awardAbout = Rml::String();
    m_awardPicture = "none";
    if (m_award >= static_cast<int>(m_now.awards.size()) || m_now.awards[m_award].levels.empty())
        return;
    const CareerAward& award = m_now.awards[m_award];
    const CareerLevel& top = award.levels[std::max(0, award.has - 1)];
    m_awardName = top.name;
    m_awardPicture = image(top.picture);
    m_awardHas = award.has > 0;
    m_awardSince = award.has ? since(top) : m_text("career.notYet");
    m_awardAbout = award.about;
    for (const CareerLevel& level : award.levels)
    {
        ShownCareerRow one;
        one.name = award.levels.size() > 1 ? m_text("award.level" + std::to_string(&level - &award.levels[0] + 1)) : m_text("award.asks");
        one.picture = image(level.picture);
        one.bare = level.picture.empty();
        for (const CareerNeed& need : level.needs)
            one.note += (one.note.empty() ? std::string() : " " + m_text("need.and") + " ") + asks(need);
        const CareerNeed* const need = furthest(level);
        one.has = level.has;
        one.value = level.has ? since(level) : need ? stands(*need) : std::string();
        one.part = percent(level.has ? 1.0 : need ? need->part : 0.0);
        m_levels.push_back(one);
    }
}

void CareerPage::fillWeapons()
{
    m_classes.clear();
    m_guns.clear();
    m_rows.clear();
    m_fits.clear();
    m_noWeapons = true;
    for (const CareerClass& one : m_now.classes)
        m_noWeapons = m_noWeapons && one.guns.empty();
    const auto closed = [this](const CareerClass& one) {
        for (const CareerGun& gun : one.guns)
            if (gun.level > one.opened)
                return true;
        return false;
    };
    if (m_class < 0 && !m_noWeapons)            // the first with something to open
    {
        for (std::size_t i = 0; i < m_now.classes.size() && m_class < 0; ++i)
            if (closed(m_now.classes[i]))
                m_class = static_cast<int>(i);
        for (std::size_t i = 0; i < m_now.classes.size() && m_class < 0; ++i)
            if (!m_now.classes[i].guns.empty())
                m_class = static_cast<int>(i);
    }
    for (std::size_t i = 0; i < m_now.classes.size(); ++i)
    {
        const CareerClass& from = m_now.classes[i];
        int most = 0;
        for (const CareerGun& gun : from.guns)
            most = std::max(most, gun.level);
        ShownCareerRow one;
        one.name = from.name.empty() ? m_text("count.class" + std::to_string(i)) : from.name;
        one.picture = image(from.icon);
        one.bare = from.icon.empty();
        one.note = filled(filled(m_text("career.of"), "#1", std::to_string(std::min(from.opened, most))), "#2", std::to_string(most));
        one.chosen = static_cast<int>(i) == m_class;
        one.has = most > 0;
        m_classes.push_back(one);
    }
    m_mayOpen = false;
    m_order = m_facts = m_openName = m_openNote = m_fitsOf = Rml::String();
    if (m_class < 0 || m_class >= static_cast<int>(m_now.classes.size()) || m_now.classes[m_class].guns.empty())
        return;
    const CareerClass& mine = m_now.classes[m_class];
    if (m_gun < 0 || m_gun >= static_cast<int>(mine.guns.size()))
    {
        m_gun = static_cast<int>(mine.guns.size()) - 1;
        for (std::size_t i = mine.guns.size(); i-- > 0;)            // the next that he could open
            if (mine.guns[i].level > mine.opened)
                m_gun = static_cast<int>(i);
    }
    m_order = filled(m_text("career.order"), "#", m_classes[m_class].name);
    for (std::size_t i = 0; i < mine.guns.size(); ++i)
    {
        const CareerGun& from = mine.guns[i];
        ShownCareerRow one;
        one.name = from.name;
        one.picture = image(from.icon);
        one.bare = from.icon.empty();
        one.has = from.level <= mine.opened;
        one.asks = !one.has && from.level == mine.opened + 1 && m_now.toOpen > 0;
        one.note = m_text(!from.level ? "career.gunBase" : one.has ? "career.gunOpen" : one.asks ? "career.gunMay" : "career.gunClosed");
        one.chosen = static_cast<int>(i) == m_gun;
        m_guns.push_back(one);
    }
    const CareerGun& shown = mine.guns[m_gun];
    const CareerGun& base = mine.guns[0];
    const bool differs = &shown != &base;
    m_facts = filled(m_text(differs ? "career.gain" : "career.gunFacts"), "#", shown.name);
    arsenal::Scale scale;
    for (const CareerClass& one : m_now.classes)
        for (const CareerGun& gun : one.guns)
            scale.add(gun.facts);
    // What tells two rifles apart; the arsenal has all of it.
    static const arsenal::Fact kShown[] = { arsenal::Damage, arsenal::Rate, arsenal::Moving, arsenal::Recoil, arsenal::AimTime, arsenal::Magazine };
    const std::vector<arsenal::Row> rows = arsenal::rows(differs ? base.facts : shown.facts, shown.facts, scale);
    for (const arsenal::Fact fact : kShown)
        for (const arsenal::Row& row : rows)
            if (row.fact == fact)
            {
                ShownCareerRow one;
                one.name = m_text(std::string("fact.") + factName(fact));
                one.note = differs ? factTold(m_text, fact, base.facts) : std::string();
                one.value = factTold(m_text, fact, shown.facts);
                one.part = percent(row.partAfter);
                one.better = differs ? row.better : 0;
                m_rows.push_back(one);
            }
    m_mayOpen = shown.level == mine.opened + 1 && m_now.toOpen > 0;
    m_openName = filled(m_text(m_asked == 1 ? "career.openSure" : "career.openGun"), "#", shown.name);
    m_openNote = shown.level <= mine.opened ? m_text(shown.level ? "career.openHas" : "career.openBase")
        : m_mayOpen ? filled(m_text("career.openAfter"), "#", std::to_string(m_now.toOpen - 1))
        : shown.level > mine.opened + 1 ? m_text("career.openOrder") : m_text("career.openRank");
    m_fitsOf = shown.fits.empty() ? std::string() : filled(m_text("career.fitsOf"), "#", shown.name);
    for (const CareerFit& from : shown.fits)
    {
        ShownCareerRow one;
        one.name = from.name;
        one.picture = image(from.icon);
        one.bare = from.icon.empty();
        one.has = shown.kills >= from.least;
        one.note = one.has ? m_text("career.fitOpen") : filled(filled(m_text("career.of"), "#1", grouped(shown.kills)), "#2", grouped(from.least));
        one.part = percent(from.least ? static_cast<double>(shown.kills) / from.least : 1.0);
        m_fits.push_back(one);
    }
}

void CareerPage::fill(Rml::DataModelHandle& model, const Rml::String& player)
{
    (void)player;
    m_shownThere = m_now.there && !m_now.ranks.empty();
    if (m_shownThere)
    {
        const int rank = std::max(0, std::min(m_now.rank, static_cast<int>(m_now.ranks.size()) - 1)), last = static_cast<int>(m_now.ranks.size()) - 1;
        const CareerRank& now = m_now.ranks[rank];
        m_picture = image(now.picture);
        m_name = now.name;
        m_points = filled(m_text("career.points"), "#", grouped(m_now.points));
        m_line = m_points + " \xC2\xB7 " + filled(m_text(m_now.rounds == 1 ? "career.round1" : "career.roundsOf"), "#", grouped(m_now.rounds)) + " \xC2\xB7 "
               + filled(m_text("career.hoursOf"), "#", lasts(static_cast<long>(m_now.hours * 3600.0)));
        const bool more = rank < last;
        const long from = now.points, to = more ? m_now.ranks[rank + 1].points : now.points;
        m_part = percent(more && to > from ? static_cast<double>(m_now.points - from) / (to - from) : 1.0);
        m_from = grouped(from);
        m_to = more ? grouped(to) : std::string();
        m_left = !more ? m_text("career.last") : m_now.roundsLeft > 0
               ? filled(filled(m_text(m_now.roundsLeft == 1 ? "career.leftRound1" : "career.leftRounds"), "#1", grouped(to - m_now.points)), "#2", grouped(m_now.roundsLeft))
               : filled(m_text("career.left"), "#", grouped(to - m_now.points));
        m_next = more ? image(m_now.ranks[rank + 1].picture) : Rml::String("none");
        m_nextName = more ? m_now.ranks[rank + 1].name : std::string();
        m_nextOpens = more && m_now.ranks[rank + 1].opens ? m_text("career.opensOne") : std::string();
        m_toOpen = m_now.toOpen == 1 ? m_text("career.toOpen1") : m_now.toOpen ? filled(m_text("career.toOpen"), "#", std::to_string(m_now.toOpen)) : m_text("career.toOpen0");
        m_toOpenShort = m_now.toOpen == 1 ? m_text("career.chip1") : m_now.toOpen ? filled(m_text("career.chip"), "#", std::to_string(m_now.toOpen)) : std::string();
        m_opensAll = m_now.toOpen > 0;

        m_ranks.clear();
        const int first = std::max(0, std::min(rank - 5, last + 1 - static_cast<int>(kPath)));
        int waits = m_now.toOpen;           // the weapons of his last ranks are those that he has not chosen
        for (int i = std::min(last, first + static_cast<int>(kPath) - 1); i >= first; --i)
        {
            const CareerRank& from2 = m_now.ranks[i];
            ShownRank one;
            one.name = from2.name;
            one.picture = image(from2.picture);
            one.points = filled(m_text("career.points"), "#", grouped(from2.points));
            one.has = i <= rank;
            one.now = i == rank;
            if (one.has && from2.opens && waits > 0)
                one.asks = true, waits -= from2.opens;
            one.note = !from2.opens ? std::string() : m_text(one.asks ? "career.pathAsks" : one.has ? "career.pathHas" : "career.pathOne");
            m_ranks.insert(m_ranks.begin(), one);
        }

        m_last.clear();
        m_lastTitle = m_now.lastDay ? filled(filled(m_text("career.lastRound"), "#1", m_now.lastPlace), "#2", lasts(m_now.lastSeconds)) : m_text("career.noRound");
        m_lastPoints = m_now.lastDay ? filled(m_text("career.points"), "#", (m_now.lastPoints >= 0 ? "+" : "") + grouped(m_now.lastPoints)) : Rml::String();
        for (const auto& from2 : m_now.last)
        {
            ShownCareerRow one;
            one.name = m_text("last." + from2.first);
            one.value = grouped(from2.second);
            m_last.push_back(one);
        }

        m_soon.clear();
        for (const std::pair<int, int>& one : m_now.soon)
        {
            const CareerAward& award = m_now.awards[one.first];
            const CareerLevel& level = award.levels[one.second - 1];
            const CareerNeed* const need = furthest(level);
            ShownCareerRow shown;
            shown.name = level.name;
            shown.picture = image(level.picture);
            shown.bare = level.picture.empty();
            shown.note = need ? asks(*need) : std::string();
            shown.value = need ? stands(*need) : std::string();
            shown.part = percent(need ? need->part : 0.0);
            m_soon.push_back(shown);
        }

        fillWeapons();
        fillAwards();

        m_numbers.clear();
        const auto told = [this](const char* name, const std::string& value) { ShownCareerRow one; one.name = m_text(name); one.value = value; m_numbers.push_back(one); };
        told("career.kills", grouped(m_now.kills));
        told("career.ratio", number(static_cast<double>(m_now.kills) / std::max(1L, m_now.deaths), 1));
        told("career.teamwork", grouped(m_now.teamwork));
        told("career.hours", lasts(static_cast<long>(m_now.hours * 3600.0)));
        told("career.rounds", grouped(m_now.rounds));
        told("career.won", grouped(m_now.won));
        told("career.best", grouped(m_now.best));
        told("career.opened", grouped(m_now.opened));

        m_weapons.clear();
        const long most = m_now.weapons.empty() ? 0 : m_now.weapons[0].least;
        for (const CareerFit& from2 : m_now.weapons)
        {
            ShownCareerRow one;
            one.name = from2.name;
            one.picture = image(from2.icon);
            one.bare = from2.icon.empty();
            one.value = grouped(from2.least);
            one.part = percent(most ? static_cast<double>(from2.least) / most : 0.0);
            m_weapons.push_back(one);
        }

        m_counts.clear();
        static const char* const kCounts[] = { "killsAs0", "killsAs1", "killsAs2", "killsAs3", "killsAs4", "killsAs5", "killsAs6", "killsKnife", "killsPistol", "killsBlast",
                                               "killsArmour", "killsHeli", "killsAir", "flags", "firstAid", "repairs", "resupplies", "timeLeads", "timeCommands" };
        for (const char* const name : kCounts)
        {
            const auto from2 = m_now.counted.find(name);
            if (from2 == m_now.counted.end())
                continue;
            ShownCareerRow one;
            one.name = m_text(std::string("last.") + name);
            one.value = std::string(name).compare(0, 4, "time") == 0 ? lasts(from2->second) : grouped(from2->second);
            m_counts.push_back(one);
        }
    }
    m_asksOpen = m_asked == 1;
    m_asksForget = m_asked == 2;
    model.DirtyAllVariables();
}

} // namespace modernmenu
#endif // BF2_MODERN_MENU_UI

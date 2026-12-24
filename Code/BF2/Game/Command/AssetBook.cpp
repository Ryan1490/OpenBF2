// [CHOSEN, not recovered] See AssetBook.h.
#include "AssetBook.h"
#include "JamField.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace command {

namespace {

const char* const kKinds[kAssetKinds] = { "scan", "drone", "artillery", "crate", "vehicle", "strike", "drop", "recon", "jam" };
const char* const kFroms[] = { "post", "link", "anywhere" };

const unsigned int kAll = ~0u;
constexpr unsigned int of(int kind) { return 1u << kind; }
const unsigned int kStrike = of(KindStrike), kFalls = of(KindGuns) | kStrike, kDrops = of(KindCrate) | of(KindVehicle) | of(KindDrop), kLooks = of(KindDrone) | of(KindRecon),
                   kFlies = kLooks | of(KindJam), kSees = of(KindScan) | kFlies;

struct Number { const char* name; float AssetSheet::* field; float least, most; unsigned int kinds; };
const Number kNumbers[] = {
    { "reloadtime", &AssetSheet::reloadTime, 5, 3600, kAll },
    { "first",      &AssetSheet::first,      0, 3600, kAll },
    { "charges",    &AssetSheet::charges,    0, 99,   kAll },
    { "minplayers", &AssetSheet::minPlayers, 0, 256,  kAll },
    { "order",      &AssetSheet::order,      0, 99,   kAll },
    { "team",       &AssetSheet::team,       0, 2,    kAll },
    { "safe",       &AssetSheet::safe,       0, 1000, kFalls | kDrops },
    { "duration",   &AssetSheet::duration,   1, 600,  kSees },
    { "radius",     &AssetSheet::radius,     0, 2000, kFalls | kFlies },
    { "follow",     &AssetSheet::follow,     0.1f, 20, kFlies },
    { "burn",       &AssetSheet::burn,       0, 1000, of(KindJam) },
    { "top",        &AssetSheet::top,        10, 5000, of(KindJam) },
    { "shells",     &AssetSheet::shells,     1, 60,   kFalls },
    { "rhythm",     &AssetSheet::rhythm,     0, 30,   kStrike },
    { "delay",      &AssetSheet::delay,      0, 60,   kFalls },
    { "angle",      &AssetSheet::angle,      10, 90,  kStrike },
    { "speed",      &AssetSheet::speed,      20, 1000, kStrike },
    { "height",     &AssetSheet::height,     5, 2000, of(KindDrop) | kStrike },
    { "count",      &AssetSheet::count,      1, 16,   of(KindDrop) },
    { "life",       &AssetSheet::life,       5, 3600, of(KindDrop) },
};

struct Word { const char* name; std::string AssetSheet::* field; unsigned int kinds; std::size_t most; };
const Word kWords[] = {
    { "name",       &AssetSheet::name,       kAll,           48 },
    { "hint",       &AssetSheet::hint,       kAll,           160 },
    { "icon",       &AssetSheet::icon,       kAll,           120 },
    { "projectile", &AssetSheet::projectile, of(KindStrike), 64 },
};

// Of what jams or looks: words out of a list, as a line of their own or as the notches of a dial.
struct Choice { const char* name; std::string AssetSheet::* field; unsigned int kinds; const char* words; };
const Choice kChoices[] = {
    { "effect",  &AssetSheet::effect,  of(KindJam), "map, lock, both, cover or decoys" },
    { "targets", &AssetSheet::targets, kFlies,      "all, or some of foot, ground, air, sea" },
    { "share",   &AssetSheet::share,   kLooks,      "commander, squad or team" },
    { "measure", &AssetSheet::measure, kLooks,      "radar or original" },
};
bool isChoice(const std::string& of, const std::string& word)
{
    return of == "effect" ? jam::effectOf(word) != 0 : of == "targets" ? jam::whoOf(word) != 0
         : of == "share" ? word == "commander" || word == "squad" || word == "team" : word == "radar" || word == "original";
}

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return text;
}

// Of a line of a .con: what stands between quotes is one word.
std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> all;
    std::string now;
    bool quoted = false, any = false;
    for (const char c : line)
    {
        if (c == '"')
        {
            quoted = !quoted;
            any = true;
        }
        else if (!quoted && (c == ' ' || c == '\t' || c == '\r'))
        {
            if (any)
                all.push_back(now);
            now.clear();
            any = false;
        }
        else if (c != '\r')
        {
            now += c;
            any = true;
        }
    }
    if (any)
        all.push_back(now);
    return all;
}

bool number(const std::string& text, float& value)
{
    char* end = 0;
    const double read = text.empty() ? 0.0 : std::strtod(text.c_str(), &end);
    if (text.empty() || !end || *end || !(read > -1.0e6 && read < 1.0e6))
        return false;
    value = static_cast<float>(read);
    return true;
}

bool isName(const std::string& text, std::size_t most)
{
    if (text.empty() || text.size() > most)
        return false;
    for (const char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return false;
    return true;
}

template <std::size_t N>
int placeOf(const std::string& text, const char* const (&all)[N])
{
    for (std::size_t i = 0; i < N; ++i)
        if (text == all[i])
            return static_cast<int>(i);
    return -1;
}

std::string shortest(float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%g", value);
    return text;
}

int notchOf(const Dial& dial, const std::vector<int>& notches, std::size_t which)
{
    const int count = static_cast<int>(dial.notches.size());
    return which < notches.size() && notches[which] >= 0 && notches[which] < count ? notches[which] : (std::max)(0, (std::min)(dial.start, count - 1));
}

// ---- the line that is sent: fields between bars

std::string safe(const std::string& text)
{
    std::string out;
    for (const char c : text)
        if (c == '|')
            out += "\\p";
        else if (c == '\\')
            out += "\\\\";
        else if (static_cast<unsigned char>(c) >= 32)
            out += c;
    return out;
}

std::vector<std::string> fieldsOf(const std::string& line)
{
    std::vector<std::string> all(1);
    for (std::size_t i = 0; i < line.size(); ++i)
        if (line[i] == '|')
            all.push_back(std::string());
        else if (line[i] == '\\' && i + 1 < line.size())
            all.back() += line[++i] == 'p' ? '|' : line[i];
        else
            all.back() += line[i];
    return all;
}

} // anonymous namespace

AssetBook::AssetBook()
{
    const char* const needs[] = { "satellite", "uav", "guns", "", "" };
    for (int kind = KindScan; kind <= KindVehicle; ++kind)
    {
        AssetSheet one;
        one.id = kKinds[kind];
        one.kind = kind;
        one.standard = true;
        one.needs = needs[kind];
        one.from = kind == KindCrate || kind == KindVehicle ? FromLink : FromPost;
        one.group = kind == KindDrone ? "uav" : "";
        one.follow = kind == KindDrone ? 1.5f : -1.0f;
        m_all.push_back(one);
    }
}

const AssetSheet* AssetBook::find(const std::string& id) const { return const_cast<AssetBook*>(this)->sheet(id); }

void AssetBook::leaveOut(const std::string& id)
{
    const AssetSheet* const one = sheet(id);
    if (one && !one->standard)
        m_all.erase(m_all.begin() + (one - &m_all[0]));
}

int AssetBook::indexOf(const std::string& id) const
{
    const AssetSheet* const found = find(id);
    return found ? static_cast<int>(found - &m_all[0]) : -1;
}

AssetSheet* AssetBook::sheet(const std::string& id)
{
    for (AssetSheet& one : m_all)
        if (one.id == id)
            return &one;
    return 0;
}

void AssetBook::read(const std::string& text, const std::string& file)
{
    std::string now;                            // the one that the lines are about
    bool skips = false;                         // it is none, and that has been told
    int line = 0;
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t end = (std::min)(text.find('\n', at), text.size());
        const std::vector<std::string> words = wordsOf(text.substr(at, end - at));
        at = end + 1;
        ++line;
        if (words.empty())
            continue;
        std::string what = lower(words[0]);
        if (what.compare(0, 13, "commandasset.") != 0)
            continue;                           // a remark, or a line of something else
        what.erase(0, 13);
        const std::string where = file + ":" + std::to_string(line) + ": ";
        const auto wrong = [this, &where](const std::string& why) { m_wrong.push_back(where + why); };
        const std::string id = words.size() > 1 ? lower(words[1]) : std::string();
        if (what == "edit")
        {
            skips = !sheet(id);
            if (skips)
                wrong("commandAsset.edit: there is no \"" + id + "\"; the five of the game are scan, drone, artillery, crate, vehicle");
            now = skips ? std::string() : id;
        }
        else if (what == "create")
        {
            const int kind = words.size() > 2 ? placeOf(lower(words[2]), kKinds) : -1;
            now.clear();
            skips = true;
            if (!isName(id, 16))
                wrong("commandAsset.create: a name of up to 16 letters, digits or _ and a kind, as in: commandAsset.create missile strike");
            else if (sheet(id))
                wrong("commandAsset.create: \"" + id + "\" is there already; commandAsset.edit changes it");
            else if (kind < KindStrike)
                wrong("commandAsset.create " + id + ": the kind is strike, drop, recon or jam");
            else if (m_all.size() >= static_cast<std::size_t>(kMostAssets))
                wrong("commandAsset.create " + id + ": there are " + std::to_string(kMostAssets) + " already");
            else
            {
                AssetSheet one;
                one.id = one.name = id;
                one.kind = kind;
                m_all.push_back(one);
                const Born born = { id, where };
                m_born.push_back(born);
                now = id;
                skips = false;
                m_changes = true;
            }
        }
        else if (what == "remove")
        {
            AssetSheet* const one = sheet(id);
            if (!one)
                wrong("commandAsset.remove: there is no \"" + id + "\"");
            else if (one->standard)
                one->removed = m_changes = true;
            else
                m_all.erase(m_all.begin() + (one - &m_all[0]));
            now.clear();
            skips = true;
        }
        else if (AssetSheet* const one = now.empty() ? 0 : sheet(now))
        {
            std::string why;
            if (value(*one, what, words, where, why))
                m_changes = true;
            else
                wrong("commandAsset." + what + ": " + why);
        }
        else if (!skips)
        {
            wrong("commandAsset." + what + ": of which one? commandAsset.edit <name> comes first");
            skips = true;
        }
    }
}

bool AssetBook::value(AssetSheet& sheet, const std::string& what, const std::vector<std::string>& words, const std::string& where, std::string& why)
{
    const std::string first = words.size() > 1 ? words[1] : std::string();
    const std::string kind = std::string(" (") + sheet.id + " is a " + kKinds[sheet.kind] + ")";
    for (const Number& one : kNumbers)
        if (what == one.name)
        {
            float read = 0.0f;
            if (!(one.kinds & of(sheet.kind)))
                why = "it has none" + kind;
            else if (!number(first, read) || read < one.least || read > one.most)
                why = "a number from " + shortest(one.least) + " to " + shortest(one.most);
            else
                sheet.*one.field = read;
            return why.empty();
        }
    for (const Word& one : kWords)
        if (what == one.name)
        {
            const std::string& text = first;
            if (!(one.kinds & of(sheet.kind)))
                why = "it has none" + kind;
            else if (text.empty() || text.size() > one.most)
                why = "a word of up to " + std::to_string(one.most) + " letters, between quotes if it has spaces";
            else
                sheet.*one.field = text;
            return why.empty();
        }
    for (const Choice& one : kChoices)
        if (what == one.name)
        {
            std::string all;
            for (std::size_t i = 1; i < words.size(); ++i)
                all += (all.empty() ? "" : "-") + lower(words[i]);
            if (!(one.kinds & of(sheet.kind)))
                why = "it has none" + kind;
            else if (!isChoice(what, all))
                why = one.words;
            else
                sheet.*one.field = all;
            return why.empty();
        }
    if (what == "group")
    {
        const std::string name = lower(first);
        if (!isName(name, 16))
            why = "a name of up to 16 letters, or none";
        else
            sheet.group = name == "none" ? std::string() : name;
    }
    else if (what == "radar")
    {
        std::string value;
        for (std::size_t i = 2; i < words.size(); ++i)
            value += (i > 2 ? " " : "") + words[i];
        if (!(kLooks & of(sheet.kind)))
            why = "it has none" + kind;
        else if (lower(first).compare(0, 5, "radar") != 0 || value.empty() || first.size() > 32 || value.size() > 200)
            why = "what comes after ObjectTemplate.Ability. in the file of a radar, as in: commandAsset.radar radarDetectProne 0";
        else if (sheet.radar.size() >= 24)
            why = "no more than 24 of them";
        else
            sheet.radar.push_back(std::make_pair(first, value));
    }
    else if (what == "needs")
    {
        const std::string post = lower(first);
        if (post != "satellite" && post != "uav" && post != "guns" && post != "none")
            why = "satellite, uav, guns or none";
        else
            sheet.needs = post == "none" ? std::string() : post;
    }
    else if (what == "from")
    {
        const int from = placeOf(lower(first), kFroms);
        if (from < 0)
            why = "post, link or anywhere";
        else
            sheet.from = from;
    }
    else if (what == "object")
    {
        if (!(of(sheet.kind) & (of(KindDrop) | of(KindRecon) | of(KindJam))))
            why = "it has none" + kind;
        else if (first.empty() || first.size() > 64 || (words.size() > 2 && words[2].size() > 64))
            why = "the name of an object, and that of the other side if it is another one";
        else
        {
            sheet.object[0] = first;
            sheet.object[1] = words.size() > 2 ? words[2] : first;
        }
    }
    else if (what == "choice")
    {
        const std::string name = lower(first), notch = words.size() > 2 ? lower(words[2]) : std::string(), times = words.size() > 3 ? lower(words[3]) : std::string();
        float factor = 0.0f;
        if (!isName(name, 12) || !isName(notch, 12) || times.size() < 2 || times[0] != 'x' || !number(times.substr(1), factor) || factor < 0.1f || factor > 20.0f)
        {
            why = "a dial, a notch and how much longer it takes, from x0.1 to x20, as in: commandAsset.choice shells 16 x1.8";
            return false;
        }
        for (const Choice& one : kChoices)
            if (name == one.name && !isChoice(name, notch))
            {
                why = std::string(one.words) + ", as one word: ground-air";
                return false;
            }
        std::size_t at = 0;
        while (at < sheet.dials.size() && sheet.dials[at].name != name)
            ++at;
        const bool ours = where.compare(0, 10, "the engine") == 0;
        if (at < sheet.dials.size() && sheet.dials[at].ours && !ours)       // the mod has a dial of its own there, or none
        {
            sheet.dials[at] = Dial();
            sheet.dials[at].name = name;
            for (std::size_t i = 0; i < m_starts.size();)
                if (m_starts[i].id == sheet.id && m_starts[i].dial == name && m_starts[i].where.compare(0, 10, "the engine") == 0)
                    m_starts.erase(m_starts.begin() + i);
                else
                    ++i;
        }
        if (at == sheet.dials.size())
        {
            if (at >= static_cast<std::size_t>(kMostDials))
            {
                why = "no more than " + std::to_string(kMostDials) + " dials";
                return false;
            }
            sheet.dials.push_back(Dial());
            sheet.dials.back().name = name;
            sheet.dials.back().ours = ours;
        }
        Dial& dial = sheet.dials[at];
        for (Notch& one : dial.notches)
            if (one.name == notch)
            {
                one.factor = factor;            // a map changes what one of them costs
                return true;
            }
        if (dial.notches.size() >= static_cast<std::size_t>(kMostNotches))
            why = "no more than " + std::to_string(kMostNotches) + " notches";
        else
        {
            Notch one;
            one.name = notch;
            one.factor = factor;
            dial.notches.push_back(one);
        }
    }
    else if (what == "nochoice")                // it stays as it is; without a name: all of them
    {
        const std::string name = lower(first);
        sheet.dials.erase(std::remove_if(sheet.dials.begin(), sheet.dials.end(), [&](const Dial& one) { return name.empty() || one.name == name; }), sheet.dials.end());
        m_starts.erase(std::remove_if(m_starts.begin(), m_starts.end(), [&](const Start& one) { return one.id == sheet.id && (name.empty() || one.dial == name); }), m_starts.end());
    }
    else if (what == "start")
    {
        const Start one = { sheet.id, lower(first), words.size() > 2 ? lower(words[2]) : std::string(), where };
        m_starts.push_back(one);                // its notches may come later
    }
    else
        why = "there is no such line";
    return why.empty();
}

std::vector<std::string> AssetBook::finish()
{
    for (const Start& start : m_starts)
    {
        AssetSheet* const one = sheet(start.id);
        bool found = !one;                      // taken out again
        for (std::size_t i = 0; one && i < one->dials.size(); ++i)
            for (std::size_t j = 0; one->dials[i].name == start.dial && j < one->dials[i].notches.size(); ++j)
                if (one->dials[i].notches[j].name == start.notch)
                {
                    one->dials[i].start = static_cast<int>(j);
                    found = true;
                }
        if (!found)
            m_wrong.push_back(start.where + "commandAsset.start: \"" + start.dial + "\" of " + start.id + " has no \"" + start.notch + "\"");
    }
    m_starts.clear();
    for (const Born& born : m_born)
    {
        const AssetSheet* const one = sheet(born.id);
        const char* const lacks = !one ? 0 : one->kind == KindStrike && one->projectile.empty() ? "projectile" : one->kind == KindDrop && one->object[0].empty() ? "object" : 0;
        if (!lacks)
            continue;
        m_wrong.push_back(born.where + "commandAsset.create " + born.id + ": left out, for it has no commandAsset." + lacks);
        m_all.erase(m_all.begin() + (one - &m_all[0]));
    }
    m_born.clear();
    std::vector<std::string> said;
    said.swap(m_wrong);
    return said;
}

namespace {

AssetAnswer no(const char* why)
{
    AssetAnswer answer;
    answer.why = why;
    return answer;
}

// Ready, but another one of its group is up.
AssetAnswer held(AssetAnswer answer, const AssetCase& now)
{
    if (!answer.ready || !now.busy)
        return answer;
    answer.ready = false;
    answer.why = "busy";
    answer.left = now.busyFor;
    return answer;
}

bool isHis(const AssetSheet& sheet, int team) { return !sheet.removed && (sheet.team < 0.5f || static_cast<int>(sheet.team + 0.5f) == team); }

// What is written beside it, for one that nothing else speaks against.
AssetAnswer limits(const AssetSheet& sheet, const AssetUse& use, const AssetCase& now, AssetAnswer answer)
{
    if (sheet.minPlayers > 0.0f && now.players < sheet.minPlayers)
        return no("few");
    if (sheet.charges >= 0.0f && use.used >= static_cast<int>(sheet.charges + 0.5f))
        return no("empty");
    const double since = now.now - now.round;
    if (sheet.first > 0.0f && since >= 0.0 && since < sheet.first)
    {
        const float left = static_cast<float>(sheet.first - since);
        if (left > answer.left)
        {
            answer.left = left;
            answer.whole = sheet.first;
        }
        answer.ready = false;
        answer.why = "cooldown";
    }
    return answer;
}

} // anonymous namespace

AssetAnswer judge(const AssetSheet& sheet, const AssetUse& use, const AssetCase& now)
{
    if (!isHis(sheet, now.team) || (!sheet.needs.empty() && !now.had))
        return no("none");
    if (!sheet.needs.empty() && !now.stands)
        return no(now.cut ? "flag" : "destroyed");
    if (!now.near)
        return no("far");
    AssetAnswer answer;
    answer.whole = use.used > 0 ? use.wait : reloadOf(sheet, std::vector<int>(), 60.0f);
    const double since = now.now - use.at;
    answer.left = use.used > 0 && since >= 0.0 && since < use.wait ? static_cast<float>(use.wait - since) : 0.0f;
    answer.ready = answer.left <= 0.0f;
    answer.why = answer.ready ? "" : "cooldown";
    return held(limits(sheet, use, now, answer), now);
}

AssetAnswer limited(const AssetSheet& sheet, const AssetUse& use, const AssetCase& now, const AssetAnswer& game)
{
    if (!isHis(sheet, now.team))
        return no("none");
    if (!game.ready && std::string(game.why) != "cooldown")
        return game;
    return held(limits(sheet, use, now, game), now);
}

float reloadOf(const AssetSheet& sheet, const std::vector<int>& notches, float base, float late, float times)
{
    float seconds = sheet.reloadTime >= 0.0f ? sheet.reloadTime : base;
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
        if (!sheet.dials[i].notches.empty())
            seconds *= sheet.dials[i].notches[notchOf(sheet.dials[i], notches, i)].factor;
    // However cheap its notches are, there is a time without it.
    const float least = sheet.kind == KindRecon || sheet.kind == KindJam ? valueOf(sheet, notches, "duration", 30.0f) + 15.0f : 5.0f;
    return (std::max)(least, (seconds + (std::max)(0.0f, late)) * (std::max)(1.0f, times));
}

bool timesOf(const AssetSheet& sheet, const std::vector<int>& notches, const std::string& what, float& times)
{
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
    {
        if (sheet.dials[i].name != what || sheet.dials[i].notches.empty())
            continue;
        const std::string& notch = sheet.dials[i].notches[notchOf(sheet.dials[i], notches, i)].name;
        return notch.size() > 1 && notch[0] == 'x' && number(notch.substr(1), times) && times > 0.0f;
    }
    return false;
}

float valueOf(const AssetSheet& sheet, const std::vector<int>& notches, const std::string& what, float otherwise)
{
    const std::string name = lower(what);
    float times = 1.0f;
    if (!timesOf(sheet, notches, name, times))
        times = 1.0f;
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
    {
        float chosen = 0.0f;
        if (sheet.dials[i].name == name && !sheet.dials[i].notches.empty() && number(sheet.dials[i].notches[notchOf(sheet.dials[i], notches, i)].name, chosen))
            return chosen;
    }
    for (const Number& one : kNumbers)
        if (name == one.name && sheet.*one.field >= 0.0f)
            return times * sheet.*one.field;
    return otherwise >= 0.0f ? times * otherwise : otherwise;
}

std::string wordOf(const AssetSheet& sheet, const std::vector<int>& notches, const std::string& what, const std::string& otherwise)
{
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
        if (sheet.dials[i].name == what && !sheet.dials[i].notches.empty())
            return sheet.dials[i].notches[notchOf(sheet.dials[i], notches, i)].name;
    for (const Choice& one : kChoices)
        if (what == one.name && !(sheet.*one.field).empty())
            return sheet.*one.field;
    return otherwise;
}

const char* dialsText()
{
    return "commandAsset.edit artillery\n"
           "commandAsset.choice shells x0.5 x0.6\n"
           "commandAsset.choice shells x1 x1\n"
           "commandAsset.choice shells x2 x1.8\n"
           "commandAsset.start shells x1\n"
           "commandAsset.choice radius x0.6 x1.3\n"
           "commandAsset.choice radius x1 x1\n"
           "commandAsset.choice radius x1.6 x1\n"
           "commandAsset.start radius x1\n"
           "commandAsset.edit drone\n"
           "commandAsset.choice radius x0.7 x0.8\n"
           "commandAsset.choice radius x1 x1\n"
           "commandAsset.choice radius x1.5 x1.5\n"
           "commandAsset.start radius x1\n"
           "commandAsset.choice duration x0.6 x0.7\n"
           "commandAsset.choice duration x1 x1\n"
           "commandAsset.choice duration x1.6 x1.6\n"
           "commandAsset.start duration x1\n";
}

const char* jammerText()
{
    return "commandAsset.create jammer jam\n"
           "commandAsset.name command.asset.jammer\n"
           "commandAsset.hint command.jammer.hint\n"
           "commandAsset.needs uav\n"
           "commandAsset.group uav\n"
           "commandAsset.reloadTime 60\n"
           "commandAsset.first 60\n"
           "commandAsset.follow 1.5\n"
           "commandAsset.choice effect map x1\n"
           "commandAsset.choice effect lock x1\n"
           "commandAsset.choice effect both x1.6\n"
           "commandAsset.choice effect cover x1.2\n"
           "commandAsset.choice effect decoys x1.3\n"
           "commandAsset.start effect both\n"
           "commandAsset.choice targets all x1\n"
           "commandAsset.choice targets foot x0.8\n"
           "commandAsset.choice targets ground x0.8\n"
           "commandAsset.choice targets air x0.8\n"
           "commandAsset.choice radius 60 x0.7\n"
           "commandAsset.choice radius 100 x1\n"
           "commandAsset.choice radius 150 x1.6\n"
           "commandAsset.start radius 100\n"
           "commandAsset.choice duration 20 x0.8\n"
           "commandAsset.choice duration 30 x1\n"
           "commandAsset.choice duration 45 x1.5\n"
           "commandAsset.start duration 30\n";
}

Shot shotAt(float x, float y, float z, float height, float angle, float turn, float speed, float gravity, float least)
{
    const float steep = (std::max)(10.0f, (std::min)(90.0f, angle)) * 0.017453293f, up = (std::max)(1.0f, height);
    const float back = angle >= 89.5f ? 0.0f : up / std::tan(steep), away = std::sqrt(back * back + up * up);
    float seconds = away / (std::max)(1.0f, speed);
    for (int i = 0; i < 200 && least > 0.0f; ++i, seconds *= 0.97f)
        if (std::hypot(back / seconds, up / seconds - 0.5f * std::fabs(gravity) * seconds) >= 1.02f * least)
            break;
    Shot shot;
    shot.x = x - back * std::cos(turn);
    shot.y = y + up;
    shot.z = z - back * std::sin(turn);
    shot.vx = (x - shot.x) / seconds;
    shot.vz = (z - shot.z) / seconds;
    shot.vy = -up / seconds + 0.5f * std::fabs(gravity) * seconds;          // what it falls by itself in that time it need not be thrown
    return shot;
}

void spread(int number, int all, float radius, unsigned int lot, float& x, float& z)
{
    if (all <= 1 || !(radius > 0.0f))
    {
        x = z = 0.0f;
        return;
    }
    // Each has a ring of the same area; from one to the next by the golden angle, and a little beside it.
    const unsigned int one = (lot + static_cast<unsigned int>(number) * 2654435761u) * 1103515245u + 12345u;
    const float loose = static_cast<float>((one >> 16) & 1023u) / 1023.0f, turn = static_cast<float>(lot % 6283u) * 0.001f + 2.3999632f * static_cast<float>(number);
    const float away = radius * std::sqrt((static_cast<float>(number) + loose) / static_cast<float>(all));
    x = away * std::cos(turn);
    z = away * std::sin(turn);
}

std::string tellOf(const AssetSheet& sheet)
{
    std::string line = safe(sheet.id) + "|" + std::to_string(sheet.kind) + "|" + std::to_string((sheet.standard ? 1 : 0) + (sheet.removed ? 2 : 0) + 4 * sheet.from) + "|" + shortest(sheet.radius)
        + "|" + shortest(sheet.delay) + "|" + shortest(sheet.order) + "|" + shortest(sheet.duration) + "|" + shortest(sheet.reloadTime) + "|" + safe(sheet.needs) + "|" + safe(sheet.name) + "|" + safe(sheet.hint) + "|" + safe(sheet.icon) + "|" + shortest(sheet.follow);
    for (const Dial& dial : sheet.dials)
    {
        line += "|" + safe(dial.name) + "|" + std::to_string(dial.start) + "|" + std::to_string(dial.notches.size());
        for (const Notch& one : dial.notches)
            line += "|" + safe(one.name) + "|" + shortest(one.factor);
    }
    return line + "|.";
}

bool readTold(const std::string& line, AssetSheet& sheet)
{
    const std::vector<std::string> fields = fieldsOf(line);
    AssetSheet one;
    float kind = 0.0f, flags = 0.0f;
    if (fields.size() < 14 || fields.back() != "." || !isName(fields[0], 16) || !number(fields[1], kind) || kind < 0.0f || kind >= kAssetKinds || !number(fields[2], flags) || flags < 0.0f || flags > 11.0f
        || !number(fields[3], one.radius) || !number(fields[4], one.delay) || !number(fields[5], one.order) || !number(fields[6], one.duration)
        || !number(fields[7], one.reloadTime) || !number(fields[12], one.follow))
        return false;
    one.id = fields[0];
    one.kind = static_cast<int>(kind);
    one.standard = (static_cast<int>(flags) & 1) != 0;
    one.removed = (static_cast<int>(flags) & 2) != 0;
    one.from = static_cast<int>(flags) / 4;
    one.needs = fields[8];
    one.name = fields[9];
    one.hint = fields[10];
    one.icon = fields[11];
    for (std::size_t at = 13; at + 1 < fields.size();)
    {
        Dial dial;
        float start = 0.0f, count = 0.0f;
        if (at + 3 >= fields.size() || !isName(fields[at], 12) || !number(fields[at + 1], start) || !number(fields[at + 2], count) || count < 1.0f || count > kMostNotches || start < 0.0f || start >= count
            || one.dials.size() >= static_cast<std::size_t>(kMostDials) || at + 3 + 2 * static_cast<std::size_t>(count) >= fields.size())
            return false;
        dial.name = fields[at];
        dial.start = static_cast<int>(start);
        at += 3;
        for (int i = 0; i < static_cast<int>(count); ++i, at += 2)
        {
            Notch notch;
            notch.name = fields[at];
            if (!isName(notch.name, 12) || !number(fields[at + 1], notch.factor) || !(notch.factor >= 0.05f && notch.factor <= 20.0f))
                return false;
            dial.notches.push_back(notch);
        }
        one.dials.push_back(dial);
    }
    sheet = one;
    return true;
}

} // namespace command
} // namespace hfe
} // namespace dice

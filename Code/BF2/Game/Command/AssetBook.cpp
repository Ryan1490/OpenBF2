// [CHOSEN, not recovered] See AssetBook.h.
#include "AssetBook.h"
#include "JamField.h"
#include "ScanLine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace command {

namespace {

const char* const kKinds[kAssetKinds] = { "scan", "drone", "artillery", "crate", "vehicle", "strike", "drop", "recon", "jam", "reinforce", "aircraft" };
const char* const kFroms[] = { "post", "link", "anywhere" };

const unsigned int kAll = ~0u;
constexpr unsigned int of(int kind) { return 1u << kind; }
const unsigned int kStrike = of(KindStrike), kFalls = of(KindGuns) | kStrike, kDrops = of(KindCrate) | of(KindVehicle) | of(KindDrop), kLooks = of(KindDrone) | of(KindRecon),
                   kFlies = kLooks | of(KindJam), kSees = of(KindScan) | kFlies, kMen = of(KindReinforce), kShip = of(KindAircraft);

struct Number { const char* name; float AssetSheet::* field; float least, most; unsigned int kinds; };
const Number kNumbers[] = {
    { "reloadtime", &AssetSheet::reloadTime, 5, 3600, kAll },
    { "first",      &AssetSheet::first,      0, 3600, kAll },
    { "charges",    &AssetSheet::charges,    0, 99,   kAll },
    { "minplayers", &AssetSheet::minPlayers, 0, 256,  kAll },
    { "order",      &AssetSheet::order,      0, 99,   kAll },
    { "team",       &AssetSheet::team,       0, 2,    kAll },
    { "safe",       &AssetSheet::safe,       0, 1000, kFalls | kDrops | kMen | kShip },
    { "duration",   &AssetSheet::duration,   1, 600,  kSees | kMen | kShip },
    { "radius",     &AssetSheet::radius,     0, 2000, kFalls | kFlies | kMen | kShip | of(KindScan) },
    { "follow",     &AssetSheet::follow,     0.1f, 20, kFlies },
    { "pace",       &AssetSheet::pace,       10, 400, kLooks | of(KindScan) },
    { "lying",      &AssetSheet::lying,      0, 400,  of(KindScan) },
    { "burn",       &AssetSheet::burn,       0, 1000, of(KindJam) },
    { "top",        &AssetSheet::top,        10, 5000, of(KindJam) },
    { "shells",     &AssetSheet::shells,     1, 60,   kFalls },
    { "rhythm",     &AssetSheet::rhythm,     0, 30,   kFalls },
    { "delay",      &AssetSheet::delay,      0, 60,   kFalls | kMen | kShip },
    { "angle",      &AssetSheet::angle,      10, 90,  kStrike },
    { "speed",      &AssetSheet::speed,      20, 1000, kStrike | kShip },
    { "speed",      &AssetSheet::speed,      3, 200,  kFlies },
    { "height",     &AssetSheet::height,     0, 2000, of(KindDrop) | kStrike | kMen | kShip },
    { "count",      &AssetSheet::count,      1, 16,   of(KindDrop) },
    { "life",       &AssetSheet::life,       5, 3600, of(KindDrop) },
    { "places",     &AssetSheet::places,     1, 64,   kMen },
    { "clear",      &AssetSheet::clear,      0, 1000, kMen },
    { "glide",      &AssetSheet::glide,      0, 5,    kMen },
    { "health",     &AssetSheet::health,     1, 100000, kShip },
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
    { "effect",  &AssetSheet::effect,  of(KindJam), "blind, shield, both or decoys" },
    { "targets", &AssetSheet::targets, kFlies,      "all, or some of foot, ground, air, sea" },
    { "share",   &AssetSheet::share,   kLooks | of(KindScan), "commander, squad or team" },
    { "measure", &AssetSheet::measure, kLooks,      "radar or original" },
    { "mode",    &AssetSheet::mode,    kLooks,      "sweep, cone, pulse or steady" },
    { "mode",    &AssetSheet::mode,    of(KindScan), "pass, back or strip" },
    { "direction", &AssetSheet::direction, of(KindScan), "east or south" },
    { "path",    &AssetSheet::path,    kFlies,      "still, once, back or loop" },
    { "who",     &AssetSheet::who,     kMen,        "squad or team" },
    { "gunner",  &AssetSheet::gunner,  kShip,       "commander, auto or none" },
};
// Of those of that name the one for this kind, else the first of them; null: there is no such choice.
const Choice* choiceFor(int kind, const std::string& name)
{
    const Choice* first = 0;
    for (const Choice& one : kChoices)
        if (name == one.name)
        {
            if (one.kinds & of(kind))
                return &one;
            first = first ? first : &one;
        }
    return first;
}
std::string lower(std::string text);

// What a client may be told to draw: a word, or a picture in Menu/Pages of its mod.
bool isLook(const std::string& word, std::string& read)
{
    static const char* const kLookWords[] = { "lost", "snow", "waves", "glitch", "dead", "beam", "rings" };
    read = lower(word);
    for (const char* const one : kLookWords)
        if (read == one)
            return true;
    read = word;
    return word.find('.') != std::string::npos && link::isPlain(word);
}
bool isColour(const std::string& word, std::string& read)
{
    static const char kDigits[] = "0123456789abcdef";
    read = lower(word);
    if (read.size() == 7 && read[0] == '#' && read.find_first_not_of(kDigits, 1) == std::string::npos)
        return true;
    int part[3] = { -1, -1, -1 };
    char rest = 0;
    if (std::sscanf(word.c_str(), "%d/%d/%d%c", &part[0], &part[1], &part[2], &rest) != 3)
        return false;
    read = "#";
    for (const int one : part)
    {
        if (one < 0 || one > 255)
            return false;
        read += kDigits[one / 16];
        read += kDigits[one % 16];
    }
    return true;
}
bool isChoice(int kind, const std::string& of, const std::string& word)
{
    scan::Way way = scan::Pass;
    bool south = false;
    return of == "mode" && kind == KindScan ? scan::wayOf(word, way) : of == "direction" ? scan::sideOf(word, south) : of == "effect" ? jam::effectOf(word) != 0 : of == "targets" ? jam::whoOf(word) != 0
         : of == "share" ? word == "commander" || word == "squad" || word == "team" : of == "who" ? word == "squad" || word == "team"
         : of == "gunner" ? word == "commander" || word == "auto" || word == "none" : of == "path" ? word == "still" || route::endOf(word) != route::Still
         : of == "mode" ? word == "sweep" || word == "cone" || word == "pulse" || word == "steady" : word == "radar" || word == "original";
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
    const int count = placesOf(dial);
    return which < notches.size() && notches[which] >= 0 && notches[which] < count ? notches[which] : (std::max)(goes(dial) ? -1 : 0, (std::min)(dial.start, count - 1));
}

// What a template is, and what that makes of it. The names of the crate and of the vehicle are those that the original game itself looks for.
struct Type { const char* name; int kind; const char* owner; };
const Type kTypes[] = {
    { "rcsatellite", KindScan, 0 }, { "rcuav", KindDrone, 0 }, { "rcartillery", KindGuns, 0 }, { "supplyobject", KindCrate, "supply_crate" }, { "dropvehicle", KindVehicle, "dropvehicle" },
    { "rcstrike", KindStrike, 0 }, { "rcdrop", KindDrop, 0 }, { "rcrecon", KindRecon, 0 }, { "rcjammer", KindJam, 0 }, { "rcparadrop", KindReinforce, 0 }, { "rcgunship", KindAircraft, 0 } };
const char kLine[] = "ObjectTemplate.asset.";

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

void AssetBook::without(const std::string& id)
{
    AssetSheet* const one = sheet(id);
    if (one && one->standard)
        one->removed = true;
    else
        leaveOut(id);
}

int AssetBook::indexOf(const std::string& id) const
{
    const AssetSheet* const found = find(id);
    return found ? static_cast<int>(found - &m_all[0]) : -1;
}

void AssetBook::fit(int asset, const std::string& dial, float own)
{
    if (asset < 0 || asset >= static_cast<int>(m_all.size()) || !(own > 0.0f))
        return;
    AssetSheet& one = m_all[asset];
    for (const Number& known : kNumbers)
        if (dial == known.name && one.*known.field >= 0.0f)
            return;
    for (Dial& each : one.dials)
        if (goes(each) && each.name == dial)
        {
            each.own = own;
            each.least = (std::min)(each.least, own);
            while (each.most < own)
                each.most += each.step;
        }
}

AssetSheet* AssetBook::sheet(const std::string& id)
{
    for (AssetSheet& one : m_all)
        if (one.id == id)
            return &one;
    return 0;
}

// The template `owner` is of that type: from now on its lines mean something.
void AssetBook::made(const std::string& owner, const std::string& type, const std::string& where)
{
    const std::string name = lower(owner), is = lower(type);
    const Type* found = 0;
    for (const Type& one : kTypes)
        if (is == one.name && (!one.owner || name == one.owner))
            found = &one;
    if (!found || m_owners.count(name))
        return;
    const std::string id = found->kind < KindStrike ? kKinds[found->kind] : name;
    if (found->kind >= KindStrike)
    {
        if (!isName(id, link::kAssetName) || sheet(id))
            m_wrong.push_back(where + owner + ": left out, for its name is one of the game or longer than 40 letters");
        else if (m_all.size() >= static_cast<std::size_t>(kMostAssets))
            m_wrong.push_back(where + owner + ": left out, for there are " + std::to_string(kMostAssets) + " already");
        else
        {
            AssetSheet one;
            one.id = id;
            one.name = owner;
            one.kind = found->kind;
            one.needs = owner;                  // as the drone hangs on the trailer that carries UAVControlObject
            m_all.push_back(one);
            const Born born = { id, where };
            m_born.push_back(born);
            m_changes = true;
        }
    }
    m_owners[name] = id;
    std::vector<Waits> waited;
    waited.swap(m_waits[name]);
    m_waits.erase(name);
    for (const Waits& one : waited)
        say(owner, one.words, one.where);
}

// `words`: what stands after "ObjectTemplate.asset."
void AssetBook::say(const std::string& owner, const std::vector<std::string>& words, const std::string& where)
{
    const std::string name = lower(owner);
    const std::map<std::string, std::string>::const_iterator known = m_owners.find(name);
    if (words.empty())
        return;
    if (known == m_owners.end())                // its type may be said later
    {
        const Waits one = { words, where };
        m_waits[name].push_back(one);
        return;
    }
    AssetSheet* const one = sheet(known->second);
    std::string why;
    const std::string what = lower(words[0]);
    if (!one)
        return;                                 // left out, and that has been told
    if (what == "enabled")                      // a level does without it
    {
        if (words.size() != 2 || (words[1] != "0" && words[1] != "1"))
            why = "0 or 1";
        else
        {
            one->removed = words[1] == "0";
            m_changes = true;
        }
    }
    else if (value(*one, what, words, where, why))
        m_changes = true;
    if (!why.empty())
        m_wrong.push_back(where + kLine + words[0] + ": " + why);
}

const std::vector<std::string>& AssetBook::lines()
{
    static const std::vector<std::string> all = { "enabled", "name", "hint", "icon", "post", "from", "group", "team", "order", "minPlayers", "reloadTime", "first", "charges", "choice", "range",
        "noChoice", "start", "radius", "duration", "follow", "path", "speed", "pace", "lying", "mode", "direction", "targets", "share", "measure", "radar", "effect", "burn", "top", "projectile", "shells", "rhythm", "delay",
        "angle", "height", "safe", "object", "count", "life", "who", "places", "clear", "glide", "orbit", "gun", "noGun", "gunner", "health", "body", "look", "lookColor", "lookFrames" };
    return all;
}

// A .con or a .tweak as it stands in a mod, for who has no console: the page where a match is made, and the tests.
void AssetBook::read(const std::string& text, const std::string& file)
{
    std::string owner;                          // the template that is active
    int line = 0;
    bool out = false;
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t end = (std::min)(text.find('\n', at), text.size());
        std::vector<std::string> words = wordsOf(text.substr(at, end - at));
        at = end + 1;
        ++line;
        if (words.empty())
            continue;
        const std::string what = lower(words[0]), where = file + ":" + std::to_string(line) + ": ";
        out = what == "beginrem" || (out && what != "endrem");
        if (out)
            continue;
        if ((what == "objecttemplate.create" || what == "objecttemplate.activesafe") && words.size() > 2)
        {
            owner = words[2];
            made(owner, words[1], where);       // SupplyObject and DropVehicle are types by themselves
        }
        else if (what == "objecttemplate.active" && words.size() > 1)
            owner = words[1];
        else if (what == "objecttemplate.rctype" && words.size() > 1)
            made(owner, words[1], where);
        else if (what.compare(0, sizeof(kLine) - 1, lower(kLine)) == 0)
        {
            words[0].erase(0, sizeof(kLine) - 1);
            say(owner, words, where);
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
            why.clear();
            if (!(one.kinds & of(sheet.kind)))
            {
                why = "it has none" + kind;         // unless there is another line of that name for this kind
                continue;
            }
            if (!number(first, read) || read < one.least || read > one.most)
                why = "a number from " + shortest(one.least) + " to " + shortest(one.most);
            else
                sheet.*one.field = read;
            return why.empty();
        }
    if (!why.empty())
        return false;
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
    if (const Choice* const known = choiceFor(sheet.kind, what))
        {
            const Choice& one = *known;
            std::string all;
            for (std::size_t i = 1; i < words.size(); ++i)
                all += (all.empty() ? "" : "-") + lower(words[i]);
            if (!(one.kinds & of(sheet.kind)))
                why = "it has none" + kind;
            else if (!isChoice(sheet.kind, what, all))
                why = one.words;
            else
                sheet.*one.field = what == "effect" ? jam::effectWord(all) : all;
            return why.empty();
        }
    if (what == "look" || what == "lookcolor" || what == "lookframes")
    {
        if (!(kFlies & of(sheet.kind)))
            why = "it has none" + kind;
        else if (what == "lookframes")
        {
            float frames = 0.0f, rate = 12.0f;
            if (!number(first, frames) || frames < 1.0f || frames > 64.0f || (words.size() > 2 && (!number(words[2], rate) || rate < 0.0f || rate > 60.0f)))
                why = "how many frames the picture has side by side (1 to 64), and how many of them a second (0 to 60; 12)";
            else
            {
                sheet.lookFrames = static_cast<int>(frames + 0.5f);
                sheet.lookRate = rate;
            }
        }
        else
        {
            std::string read[2];
            for (std::size_t i = 1; i < 3 && i < words.size() && why.empty(); ++i)
                if (what == "look" ? !isLook(words[i], read[i - 1]) : !isColour(words[i], read[i - 1]))
                    why = what == "look" ? "beam, lost, snow, waves, glitch, dead, rings or a picture like images/my_jam.png, for its side and then for the other one"
                                         : "a colour, #ff605a or 255/96/90, for its side and then for the other one";
            if (first.empty())
                why = "a word for its side, and one for the other one";
            for (int side = 0; side < 2 && why.empty(); ++side)
                if (!read[side].empty())
                    (what == "look" ? sheet.look : sheet.lookColour)[side] = read[side];
        }
    }
    else if (what == "group")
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
            why = "what comes after ObjectTemplate.Ability. in the file of a radar, as in: ObjectTemplate.asset.radar radarDetectProne 0";
        else if (sheet.radar.size() >= 24)
            why = "no more than 24 of them";
        else
            sheet.radar.push_back(std::make_pair(first, value));
    }
    else if (what == "post")
    {
        const std::string post = lower(first);
        if (first.empty() || first.size() > 64)
            why = "RCSatellite, RCUav, RCArtillery, the name of a template that something on the level carries, or none";
        else
            sheet.needs = post == "none" ? std::string() : post == "rcsatellite" ? "satellite" : post == "rcuav" ? "uav" : post == "rcartillery" ? "guns" : first;
    }
    else if (what == "from")
    {
        const int from = placeOf(lower(first), kFroms);
        if (from < 0)
            why = "post, link or anywhere";
        else
            sheet.from = from;
    }
    else if (what == "orbit")
    {
        float high = 0.0f, wide = 0.0f;
        if (!(kShip & of(sheet.kind)))
            why = "it has none" + kind;
        else if (!number(first, high) || words.size() < 3 || !number(words[2], wide) || high < 50.0f || high > 2000.0f || wide < 50.0f || wide > 3000.0f)
            why = "how high (50 to 2000) and how far from the place (50 to 3000), metres, as in: ObjectTemplate.asset.orbit 250 600";
        else
        {
            sheet.height = high;
            sheet.circle = wide;
        }
    }
    else if (what == "gun")
    {
        Gun gun;
        float shells = 0.0f;
        const bool fast = words.size() < 5 || (number(words[4], gun.speed) && gun.speed >= 20.0f && gun.speed <= 1500.0f);
        gun.projectile = first;
        if (!(kShip & of(sheet.kind)))
            why = "it has none" + kind;
        else if (first.empty() || first.size() > 64 || words.size() < 4 || !number(words[2], shells) || !number(words[3], gun.every) || shells < 1.0f || shells > 60.0f || gun.every < 0.2f
                 || gun.every > 120.0f || !fast)
            why = "a projectile, how many shells (1 to 60), every so many seconds (0.2 to 120), and how fast they go (20 to 1500; 300), as in: ObjectTemplate.asset.gun my_shell_105 1 6";
        else if (sheet.guns.size() >= static_cast<std::size_t>(kMostGuns))
            why = "no more than " + std::to_string(kMostGuns) + " guns";
        else
        {
            gun.shells = static_cast<int>(shells + 0.5f);
            sheet.guns.push_back(gun);
        }
    }
    else if (what == "nogun" && (kShip & of(sheet.kind)))           // a level gives it others
        sheet.guns.clear();
    else if (what == "object" || (what == "body" && (kShip & of(sheet.kind))))
    {
        if (!(of(sheet.kind) & (of(KindDrop) | of(KindRecon) | of(KindJam) | kShip)))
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
        const std::string name = lower(first), times = words.size() > 3 ? lower(words[3]) : std::string();
        std::string notch = words.size() > 2 ? lower(words[2]) : std::string();
        float factor = 0.0f;
        if (!isName(name, 12) || !isName(notch, 12) || times.size() < 2 || times[0] != 'x' || !number(times.substr(1), factor) || factor < 0.1f || factor > 20.0f)
        {
            why = "a dial, a notch and how much longer it takes, from x0.1 to x20, as in: ObjectTemplate.asset.choice shells 16 x1.8";
            return false;
        }
        const Choice* const known = choiceFor(sheet.kind, name);
        if (known && (known->kinds & of(sheet.kind)) && !isChoice(sheet.kind, name, notch))
        {
            why = std::string(known->words) + (name == "targets" ? ", as one word: ground-air" : "");
            return false;
        }
        if (name == "effect")                   // two older words for the same are one notch, and the later one says what it costs
            notch = jam::effectWord(notch);
        std::size_t at = 0;
        while (at < sheet.dials.size() && sheet.dials[at].name != name)
            ++at;
        if (at < sheet.dials.size() && goes(sheet.dials[at]))       // a level has notches where the mod has a number that goes
        {
            sheet.dials[at] = Dial();
            sheet.dials[at].name = name;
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
    else if (what == "range")
    {
        const std::string name = lower(first);
        Dial dial;
        dial.name = name;
        dial.start = -1;
        const auto cost = [&words](std::size_t at, float& factor) {
            return words.size() <= at || (words[at].size() > 1 && lower(words[at])[0] == 'x' && number(words[at].substr(1), factor) && factor >= 0.1f && factor <= 20.0f);
        };
        const bool known = std::any_of(std::begin(kNumbers), std::end(kNumbers), [&name](const Number& one) { return name == one.name; });
        if (!known || words.size() < 5 || !number(words[2], dial.least) || !number(words[3], dial.most) || !number(words[4], dial.step) || !(dial.least >= 0.0f) || !(dial.most > dial.least)
            || !(dial.step > 0.0f) || dial.most > 20000.0f || (dial.most - dial.least) / dial.step > kMostSteps || !cost(5, dial.low) || !cost(6, dial.high))
        {
            why = "a number, from, to, by, and how much longer it takes at either end, as in: ObjectTemplate.asset.range radius 20 200 5 x0.7 x2";
            return false;
        }
        std::size_t at = 0;
        while (at < sheet.dials.size() && sheet.dials[at].name != name)
            ++at;
        if (at < sheet.dials.size())
            sheet.dials[at] = dial;
        else if (at >= static_cast<std::size_t>(kMostDials))
            why = "no more than " + std::to_string(kMostDials) + " dials";
        else
            sheet.dials.push_back(dial);
        m_starts.erase(std::remove_if(m_starts.begin(), m_starts.end(), [&](const Start& one) { return one.id == sheet.id && one.dial == name; }), m_starts.end());
    }
    else if (what == "nochoice")                // it stays as it is; without a name: all of them
    {
        const std::string name = lower(first);
        sheet.dials.erase(std::remove_if(sheet.dials.begin(), sheet.dials.end(), [&](const Dial& one) { return name.empty() || one.name == name; }), sheet.dials.end());
        m_starts.erase(std::remove_if(m_starts.begin(), m_starts.end(), [&](const Start& one) { return one.id == sheet.id && (name.empty() || one.dial == name); }), m_starts.end());
    }
    else if (what == "start")
    {
        Start one = { sheet.id, lower(first), words.size() > 2 ? lower(words[2]) : std::string(), where };
        if (one.dial == "effect" && !jam::effectWord(one.notch).empty())
            one.notch = jam::effectWord(one.notch);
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
        float number_ = 0.0f;
        for (std::size_t i = 0; one && i < one->dials.size(); ++i)
            if (one->dials[i].name == start.dial && goes(one->dials[i]) && number(start.notch, number_))
            {
                one->dials[i].start = placeOf(one->dials[i], number_);
                found = true;
            }
        for (std::size_t i = 0; one && i < one->dials.size(); ++i)
            for (std::size_t j = 0; one->dials[i].name == start.dial && j < one->dials[i].notches.size(); ++j)
                if (one->dials[i].notches[j].name == start.notch)
                {
                    one->dials[i].start = static_cast<int>(j);
                    found = true;
                }
        if (!found)
            m_wrong.push_back(start.where + kLine + "start: \"" + start.dial + "\" of " + start.id + " has no \"" + start.notch + "\"");
    }
    m_starts.clear();
    // One that goes stands at what the asset does by itself, and reaches at least as far as that.
    for (AssetSheet& one : m_all)
        for (Dial& dial : one.dials)
            for (const Number& known : kNumbers)
                if (goes(dial) && dial.name == known.name && one.*known.field >= 0.0f)
                {
                    dial.own = one.*known.field;
                    dial.least = (std::min)(dial.least, dial.own);
                    while (dial.most < dial.own)
                        dial.most += dial.step;
                }
    for (std::size_t i = m_all.size(); i-- > static_cast<std::size_t>(KindStrike);)      // one of the five keeps its number
        if (m_all[i].removed)
            m_all.erase(m_all.begin() + i);
    for (const Born& born : m_born)
    {
        const AssetSheet* const one = sheet(born.id);
        const char* const lacks = !one ? 0 : one->kind == KindStrike && one->projectile.empty() ? "projectile" : one->kind == KindDrop && one->object[0].empty() ? "object"
                                : one->kind == KindAircraft && one->guns.empty() ? "gun" : 0;
        if (!lacks)
            continue;
        m_wrong.push_back(born.where + one->name + ": left out, for it has no " + kLine + lacks);
        m_all.erase(m_all.begin() + (one - &m_all[0]));
    }
    m_born.clear();
    for (const auto& one : m_waits)
        m_wrong.push_back(one.second.front().where + "nobody calls for that: it has no ObjectTemplate.rcType of a commander");
    m_waits.clear();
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
    if (!now.inReach)
        return no("far");
    AssetAnswer answer;
    answer.whole = use.used > 0 ? use.wait : reloadOf(sheet, std::vector<int>(), 60.0f);
    const double since = now.now - use.at;
    answer.left = use.used > 0 && since >= 0.0 && since < use.wait ? static_cast<float>(use.wait - since) : 0.0f;
    const float barred = static_cast<float>((std::min)(600.0, use.barred - now.now));
    if (barred > answer.left)
        answer.left = answer.whole = barred;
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

float lastsOf(const AssetSheet& sheet)
{
    return sheet.kind == KindRecon || sheet.kind == KindJam ? 30.0f : sheet.kind == KindReinforce ? 45.0f : sheet.kind == KindAircraft ? 60.0f : 0.0f;
}

int placesOf(const Dial& dial) { return goes(dial) ? static_cast<int>((dial.most - dial.least) / dial.step + 0.001f) + 1 : static_cast<int>(dial.notches.size()); }

float numberAt(const Dial& dial, int place) { return place < 0 ? dial.own : (std::min)(dial.most, dial.least + dial.step * static_cast<float>(place)); }

int placeOf(const Dial& dial, float number)
{
    return (std::max)(0, (std::min)(placesOf(dial) - 1, static_cast<int>(std::floor((number - dial.least) / dial.step + 0.5f))));
}

float costAt(const Dial& dial, int place)
{
    if (!goes(dial))
        return dial.notches.empty() ? 1.0f : dial.notches[(std::max)(0, (std::min)(placesOf(dial) - 1, place))].factor;
    if (place < 0)
        return 1.0f;
    const float own = dial.own > 0.0f ? dial.own : 0.5f * (dial.least + dial.most), number = numberAt(dial, place);
    if (number <= own)
        return own > dial.least ? dial.low + (1.0f - dial.low) * (number - dial.least) / (own - dial.least) : 1.0f;
    return 1.0f + (dial.high - 1.0f) * (number - own) / (dial.most - own);
}

float reloadOf(const AssetSheet& sheet, const std::vector<int>& notches, float base, float late, float times)
{
    float seconds = sheet.reloadTime >= 0.0f ? sheet.reloadTime : base;
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
        if (sheet.kind != KindScan || sheet.dials[i].name != "radius" || wordOf(sheet, notches, "mode", "pass") == "strip")      // of a scan only a strip has a width
            seconds *= costAt(sheet.dials[i], notchOf(sheet.dials[i], notches, i));
    // However cheap its notches are, there is a time without it.
    const float least = lastsOf(sheet) > 0.0f ? valueOf(sheet, notches, "duration", lastsOf(sheet)) + 15.0f : 5.0f;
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
        if (sheet.dials[i].name == name && goes(sheet.dials[i]) && notchOf(sheet.dials[i], notches, i) >= 0)
            return numberAt(sheet.dials[i], notchOf(sheet.dials[i], notches, i));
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

std::vector<int> stillOf(const AssetSheet& sheet, std::vector<int> notches)
{
    for (std::size_t i = 0; i < sheet.dials.size(); ++i)
        for (std::size_t j = 0; sheet.dials[i].name == "path" && j < sheet.dials[i].notches.size(); ++j)
            if (sheet.dials[i].notches[j].name == "still")
            {
                notches.resize((std::max)(notches.size(), i + 1), -1);
                notches[i] = static_cast<int>(j);
            }
    return notches;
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

Shot shotFrom(float x, float y, float z, float toX, float toY, float toZ, float speed, float gravity, float least)
{
    const float dx = toX - x, dy = toY - y, dz = toZ - z, away = std::sqrt(dx * dx + dy * dy + dz * dz);
    float seconds = away / (std::max)(1.0f, speed);
    for (int i = 0; i < 200 && least > 0.0f; ++i, seconds *= 0.97f)
        if (std::hypot(std::hypot(dx, dz) / seconds, dy / seconds + 0.5f * std::fabs(gravity) * seconds) >= 1.02f * least)
            break;
    Shot shot;
    shot.x = x;
    shot.y = y;
    shot.z = z;
    seconds = (std::max)(0.01f, seconds);
    shot.vx = dx / seconds;
    shot.vz = dz / seconds;
    shot.vy = dy / seconds + 0.5f * std::fabs(gravity) * seconds;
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

std::string lookOf(const AssetSheet& sheet, bool other)
{
    const int side = other ? 1 : 0;
    if (sheet.look[side].empty() && sheet.lookColour[side].empty())
        return std::string();
    return (sheet.look[side].empty() ? std::string("-") : sheet.look[side]) + "," + (sheet.lookColour[side].empty() ? std::string("-") : sheet.lookColour[side]) + ","
        + std::to_string(sheet.lookFrames) + "," + shortest(sheet.lookRate);
}

std::string tellOf(const AssetSheet& sheet)
{
    std::string line = safe(sheet.id) + "|" + std::to_string(sheet.kind) + "|" + std::to_string((sheet.standard ? 1 : 0) + (sheet.removed ? 2 : 0) + 4 * sheet.from) + "|" + shortest(sheet.radius)
        + "|" + shortest(sheet.delay) + "|" + shortest(sheet.order) + "|" + shortest(sheet.duration) + "|" + shortest(sheet.reloadTime) + "|" + safe(sheet.needs) + "|" + safe(sheet.name) + "|" + safe(sheet.hint) + "|" + safe(sheet.icon) + "|" + shortest(sheet.follow) + "|" + shortest(sheet.speed) + "|" + safe(sheet.path);
    for (const Dial& dial : sheet.dials)
    {
        line += "|" + safe(dial.name) + "|" + std::to_string(dial.start) + "|" + std::to_string(dial.notches.size());
        if (goes(dial))
            line += "|" + shortest(dial.least) + "|" + shortest(dial.most) + "|" + shortest(dial.step) + "|" + shortest(dial.low) + "|" + shortest(dial.high) + "|" + shortest(dial.own);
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
    if (fields.size() < 16 || fields.back() != "." || !isName(fields[0], link::kAssetName) || !number(fields[1], kind) || kind < 0.0f || kind >= kAssetKinds || !number(fields[2], flags) || flags < 0.0f || flags > 11.0f
        || !number(fields[3], one.radius) || !number(fields[4], one.delay) || !number(fields[5], one.order) || !number(fields[6], one.duration)
        || !number(fields[7], one.reloadTime) || !number(fields[12], one.follow) || !number(fields[13], one.speed))
        return false;
    one.id = fields[0];
    one.kind = static_cast<int>(kind);
    one.standard = (static_cast<int>(flags) & 1) != 0;
    one.removed = (static_cast<int>(flags) & 2) != 0;
    one.from = static_cast<int>(flags) / 4;
    one.needs = fields[8];
    one.name = fields[9];
    one.hint = fields[10];
    if (link::isPicture(fields[11]))
        one.icon = fields[11];
    one.path = fields[14];
    for (std::size_t at = 15; at + 1 < fields.size();)
    {
        Dial dial;
        float start = 0.0f, count = 0.0f;
        if (at + 3 >= fields.size() || !isName(fields[at], 12) || !number(fields[at + 1], start) || !number(fields[at + 2], count) || count < 0.0f || count > kMostNotches || start < -1.0f
            || one.dials.size() >= static_cast<std::size_t>(kMostDials) || at + 3 + (count < 1.0f ? 6 : 2 * static_cast<std::size_t>(count)) >= fields.size())
            return false;
        dial.name = fields[at];
        dial.start = static_cast<int>(start);
        at += 3;
        if (count < 1.0f)                       // one that goes
        {
            float* const numbers[] = { &dial.least, &dial.most, &dial.step, &dial.low, &dial.high, &dial.own };
            for (float* const each : numbers)
                if (!number(fields[at++], *each))
                    return false;
            if (!(dial.least >= 0.0f) || !(dial.most > dial.least) || !(dial.step > 0.0f) || (dial.most - dial.least) / dial.step > kMostSteps || !(dial.low >= 0.05f && dial.low <= 20.0f)
                || !(dial.high >= 0.05f && dial.high <= 20.0f) || !(dial.own >= 0.0f) || dial.start >= placesOf(dial))
                return false;
        }
        else if (start < 0.0f || start >= count)
            return false;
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

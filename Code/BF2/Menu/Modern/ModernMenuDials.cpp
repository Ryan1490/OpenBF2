// [CHOSEN, not recovered] See ModernMenuDials.h.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuDials.h"
#include "ModernMenuWords.h"

#include "../../Game/Command/ScanLine.h"
#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

const double kConeReach = 2.0;                  // times its radius: Game/Command/Flights.cpp

std::string clock(int seconds) { return std::to_string(seconds / 60) + (seconds % 60 < 10 ? ":0" : ":") + std::to_string(seconds % 60); }
std::string joined(const std::string& a, const std::string& b) { return a.empty() ? b : b.empty() ? a : a + " \xC2\xB7 " + b; }

} // anonymous namespace

void AssetDials::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownNotch>())
    {
        one.RegisterMember("name", &ShownNotch::name);
        one.RegisterMember("on", &ShownNotch::on);
        one.RegisterMember("quiet", &ShownNotch::quiet);
        one.RegisterMember("off", &ShownNotch::off);
    }
    model.RegisterArray<std::vector<ShownNotch>>();
    if (auto one = model.RegisterStruct<ShownDial>())
    {
        one.RegisterMember("name", &ShownDial::name);
        one.RegisterMember("notches", &ShownDial::notches);
        one.RegisterMember("goes", &ShownDial::goes);
        one.RegisterMember("quiet", &ShownDial::quiet);
        one.RegisterMember("own", &ShownDial::own);
        one.RegisterMember("value", &ShownDial::value);
        one.RegisterMember("told", &ShownDial::told);
    }
    model.RegisterArray<std::vector<ShownDial>>();
}

std::vector<int> AssetDials::of(const CommandAsset& asset) const
{
    std::vector<int> all;
    const auto mine = m_notches.find(asset.number);
    for (std::size_t i = 0; i < asset.dials.size(); ++i)
    {
        const int count = asset.dials[i].places(), his = mine != m_notches.end() && i < mine->second.size() ? mine->second[i] : -1;
        all.push_back(his >= 0 && his < count ? his : asset.dials[i].start);
    }
    return all;
}

std::vector<int> AssetDials::touched(const CommandAsset& asset) const
{
    const std::vector<int> stand = of(asset);
    for (std::size_t i = 0; i < asset.dials.size(); ++i)
        if (stand[i] != asset.dials[i].start)
            return stand;
    return std::vector<int>();
}

bool AssetDials::turn(const CommandAsset& asset, int dial, int by, int guns)
{
    if (dial < 0 || dial >= static_cast<int>(asset.dials.size()) || !by)
        return false;
    const CommandDial& set = asset.dials[dial];
    std::vector<int> all = of(asset);
    int to = all[dial] + by;                    // of notches: the next one
    if (set.goes())
    {
        const double value = set.numberAt(all[dial]);
        guns = set.name == "shells" ? std::max(1, guns) : 1;
        // What is wide or high goes in steps of about a tenth: a few turns of the wheel from one end to the other.
        const int step = set.name == "radius" || set.name == "height" ? std::max(1, static_cast<int>(0.09 * value / set.step + 0.5)) : 1;
        to = guns > 1 ? set.placeOf(guns * (std::floor(value / guns + 0.5) + by)) : set.placeOf(value) + by * step;
        if (guns == 1 && all[dial] < 0 && std::fabs(set.numberAt(set.placeOf(value)) - value) > 0.01 && (set.numberAt(to) - value) * by <= 0.0)
            to += by;                           // its own stands between two of its steps
    }
    to = std::max(0, std::min(set.places() - 1, to));
    if (to == all[dial])
        return false;
    all[dial] = to;
    m_notches[asset.number] = all;
    return true;
}

bool AssetDials::turnRadius(const CommandAsset& asset, int by)
{
    for (std::size_t i = 0; i < asset.dials.size(); ++i)
        if (asset.dials[i].name == "radius" && asset.dials[i].goes())
        {
            turn(asset, static_cast<int>(i), by);
            return true;
        }
    return false;
}

bool AssetDials::to(const CommandAsset& asset, int dial, int notch)
{
    if (dial < 0 || dial >= static_cast<int>(asset.dials.size()) || notch < 0 || notch >= static_cast<int>(asset.dials[dial].notches.size()))
        return false;
    std::vector<int> all = of(asset);
    all[dial] = notch;
    m_notches[asset.number] = all;
    return true;
}

std::string AssetDials::search(const CommandAsset& asset, const std::vector<int>& stand) const
{
    for (std::size_t i = 0; i < asset.dials.size() && i < stand.size(); ++i)
        if (asset.dials[i].name == "mode" && stand[i] >= 0 && stand[i] < static_cast<int>(asset.dials[i].notches.size()))
            return asset.dials[i].notches[stand[i]];
    return std::string();
}

std::string AssetDials::stands(const CommandAsset& asset, const std::string& dial) const
{
    const std::vector<int> stand = of(asset);
    for (std::size_t i = 0; i < asset.dials.size() && i < stand.size(); ++i)
        if (asset.dials[i].name == dial && stand[i] >= 0 && stand[i] < static_cast<int>(asset.dials[i].notches.size()))
            return asset.dials[i].notches[stand[i]];
    return std::string();
}

// Seconds that the line of a scan takes as it is set now (docs/command-assets.md, "The scan").
double AssetDials::scanLasts(const CommandAsset& asset, const std::vector<int>& stand) const
{
    namespace scan = dice::hfe::command::scan;
    scan::Way way = scan::Pass;
    scan::wayOf(search(asset, stand), way);
    double usual = asset.lasts, pace = 100.0;
    for (std::size_t i = 0; i < asset.dials.size() && i < stand.size(); ++i)
    {
        const CommandDial& set = asset.dials[i];
        const double told = set.goes() ? set.numberAt(stand[i]) : stand[i] >= 0 && stand[i] < static_cast<int>(set.notches.size()) ? std::atof(set.notches[stand[i]].c_str()) : 0.0;
        if (set.name == "duration" && told > 0.0)
            usual = told;
        if (set.name == "pace" && told > 0.0)
            pace = told;
    }
    return scan::lineOf(way, false, 1000.0, usual > 0.0 ? usual : 11.0, pace, 0.0, 0.0, 0.0).takes;
}

double AssetDials::wide(const CommandAsset& asset, const std::vector<int>& stand) const
{
    double metres = asset.radius;
    for (std::size_t i = 0; i < asset.dials.size() && i < stand.size(); ++i)
        if (asset.dials[i].name == "radius" && asset.dials[i].goes())
            metres = asset.dials[i].numberAt(stand[i]) > 0.0 ? asset.dials[i].numberAt(stand[i]) : metres;
        else if (asset.dials[i].name == "radius" && stand[i] >= 0 && stand[i] < static_cast<int>(asset.dials[i].notches.size()))
        {
            const std::string& told = asset.dials[i].notches[stand[i]];
            const bool times = told.size() > 1 && told[0] == 'x';
            const double number = std::atof(told.c_str() + (times ? 1 : 0));
            metres = times && number > 0.0 ? number * asset.radius : number > 0.0 ? number : metres;
        }
    return cone(asset, stand) ? metres * kConeReach : metres;
}

namespace {

// "2,5 s", "90 m": a number of a dial as it is written beside it.
Rml::String written(const CommandDial& set, double number, const AssetDials::Text& words)
{
    char text[24];
    std::snprintf(text, sizeof(text), set.step < 1.0 || std::fabs(number - std::floor(number + 0.5)) > 0.04 ? "%.1f" : "%.0f", number);
    Rml::String told = text;
    const std::size_t point = told.find('.');
    if (point != Rml::String::npos)
        told.replace(point, 1, words("squad.comma"));
    return told + (set.name == "radius" || set.name == "height" ? " m" : set.name == "duration" || set.name == "rhythm" ? " s" : set.name == "pace" ? " %" : "");
}

} // anonymous namespace

std::vector<std::pair<std::string, std::string>> AssetDials::ranges(const CommandAsset& asset) const
{
    std::vector<ShownDial> dials;
    std::string cost;
    show(asset, of(asset), dials, cost);
    std::vector<std::pair<std::string, std::string>> all;
    for (std::size_t i = 0; i < dials.size() && i < asset.dials.size(); ++i)
    {
        if (dials[i].quiet)
            continue;
        const CommandDial& set = asset.dials[i];
        std::string told;
        if (set.goes())
            told = written(set, set.numberAt(0), m_text) + " \xE2\x80\x93 " + written(set, set.numberAt(set.places() - 1), m_text);
        for (const ShownNotch& notch : dials[i].notches)
            told = notch.quiet ? told : joined(told, notch.name);
        all.push_back(std::make_pair(std::string(dials[i].name), told));
    }
    return all;
}

void AssetDials::show(const CommandAsset& asset, const std::vector<int>& stand, std::vector<ShownDial>& dials, std::string& cost) const
{
    double seconds = asset.wait, least = asset.lasts > 0.0 ? asset.lasts + 15.0 : 5.0, before = 0.0;
    for (std::size_t i = 0; i < asset.dials.size() && i < stand.size(); ++i)
    {
        const CommandDial& set = asset.dials[i];
        ShownDial dial;
        const std::string own = "dial." + set.name + "." + asset.name, exact = m_text(own);         // of a scan its pace is that of the line itself
        const std::string key = "dial." + set.name + (asset.name == "drone" && set.name == "targets" ? ".look" : ""), name = m_text(key);
        dial.name = exact != own ? exact : name == key ? set.name : name;
        dial.goes = set.goes();
        dial.quiet = contents().lists("command.quiet", set.name) || contents().lists("command.quiet", asset.name + ":" + set.name)
                  || (set.name == "pace" && search(asset, stand) == "steady")           // that one has no beam
                  || (asset.number == CommandAsset::Scan && set.name == "radius" && search(asset, stand) != "strip");          // and only a strip has a width
        if (dial.goes)
        {
            const double number = set.numberAt(stand[i]) * (set.name != "radius" ? 1.0 : asset.number == CommandAsset::Scan ? 2.0 : cone(asset, stand) ? kConeReach : 1.0);      // a strip: all of its width
            dial.value = written(set, number, m_text);
            dial.own = stand[i] < 0;
            if (number <= 0.0)
                dial.value = m_text("dial.own");
        }
        for (std::size_t j = 0; j < set.notches.size(); ++j)
        {
            ShownNotch notch;
            const std::string& told = set.notches[j];
            const std::string word = "notch." + told, said = m_text(word);
            const std::string own = "notch." + set.name + "." + told, exact = m_text(own);          // "tight" says more than half
            notch.name = exact != own ? exact : said == word ? told : said;
            if (!told.empty() && std::isdigit(static_cast<unsigned char>(told[0])))
                notch.name += set.name == "radius" || set.name == "height" ? " m" : set.name == "duration" ? " s" : "";
            notch.on = static_cast<int>(j) == stand[i];
            const std::string only = "notch.about." + set.name + "." + told;                    // what the chosen one does, where a word does not say it
            const std::string about = m_text(only) != only ? only : "notch.about." + told, does = notch.on ? m_text(about) : about;
            dial.told = does != about ? Rml::String(does) : dial.told;
            notch.quiet = !notch.on && contents().lists("command.quiet", set.name + "/" + told);
            notch.off = set.name == "count" && asset.charges >= 0 && std::atoi(told.c_str()) > asset.charges;       // so many do not fall now
            if (notch.off && notch.on)          // what he had chosen before: how many of them it will be, and why
                dial.told = filled(m_text(asset.charges == 1 ? "command.fewer1" : "command.fewer"), "#", std::to_string(asset.charges));
            dial.notches.push_back(notch);
        }
        if (asset.number != CommandAsset::Scan || set.name != "radius" || !dial.quiet)
            seconds *= set.costAt(stand[i]);
        if (set.name == "duration")
        {
            const bool notched = stand[i] >= 0 && stand[i] < static_cast<int>(set.notches.size());
            const double lasts = set.goes() ? set.numberAt(stand[i]) : notched ? std::atof(set.notches[stand[i]].c_str()) : asset.lasts;
            least = asset.lasts > 0.0 ? lasts + 15.0 : least;
            before = asset.runsFirst ? lasts : 0.0;
        }
        dials.push_back(dial);
    }
    if (asset.number == CommandAsset::Scan)
    {
        before = scanLasts(asset, stand);
        least = 5.0;
    }
    cost = filled(m_text("command.cost"), "#", clock(static_cast<int>(before + std::max(least, seconds) + 0.5)));
    if (asset.follow > 0.0)
        cost = joined(cost, filled(m_text("command.costAlong"), "#", clock(static_cast<int>(before + std::max(least, seconds * asset.follow) + 0.5))));
}

std::string AssetDials::summary(const CommandAsset& asset, const std::vector<int>& stand, const std::vector<ShownDial>& dials) const
{
    std::string told;
    for (std::size_t i = 0; i < dials.size() && i < asset.dials.size() && i < stand.size(); ++i)
    {
        const std::string& name = asset.dials[i].name;
        if (asset.number == CommandAsset::Scan && name == "radius" && search(asset, stand) != "strip")
            continue;
        const bool always = asset.dials[i].goes() && (name == "radius" || name == "duration" || name == "shells" || name == "places");
        if (!always && stand[i] == asset.dials[i].start)
            continue;
        std::string value = dials[i].value;
        for (const ShownNotch& notch : dials[i].notches)
            value = notch.on ? notch.name : value;
        told = joined(told, name == "shells" || name == "places" || name == "count" ? filled(m_text("sum." + name), "#", value) : value);
    }
    return told;
}

std::string AssetDials::wished(const CommandAsset& asset, const std::vector<int>& stand) const
{
    std::vector<ShownDial> dials;
    std::string cost;
    if (stand.empty())
        return cost;
    show(asset, stand, dials, cost);
    return summary(asset, stand, dials);
}

} // namespace modernmenu
#endif

// [CHOSEN, not recovered] docs/command-assets.md and docs/squads.md. What is set of an asset before it is used, or asked for: where its dials stand, what a page shows of them and
// what they cost. The page of the commander has one of these, and that of a leader, who asks for it as he would like to have it. Part of ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_DIALS_H
#define MENU_MODERN_DIALS_H

#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace modernmenu {

struct ShownNotch { Rml::String name; bool on = false, quiet = false, off = false; };           // quiet: it is not offered (command.quiet of contents.con); off: not now
struct ShownDial { Rml::String name; std::vector<ShownNotch> notches; bool goes = false, own = false, quiet = false; Rml::String value, told; };                // what he sets before he uses it

inline bool operator==(const ShownNotch& a, const ShownNotch& b) { return a.name == b.name && a.on == b.on && a.quiet == b.quiet && a.off == b.off; }
inline bool operator==(const ShownDial& a, const ShownDial& b)
{
    return a.name == b.name && a.goes == b.goes && a.own == b.own && a.quiet == b.quiet && a.value == b.value && a.told == b.told && a.notches == b.notches;
}

class AssetDials
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    explicit AssetDials(Text text) : m_text(std::move(text)) {}

    static void bind(Rml::DataModelConstructor& model);         // the types, once for the whole document

    std::vector<int> of(const CommandAsset& asset) const;       // where they stand: as he has left them, else as the mod has set them
    std::vector<int> touched(const CommandAsset& asset) const;  // the same; empty where all of them stand as the mod has set them
    bool turn(const CommandAsset& asset, int dial, int by, int guns = 1);       // one of its numbers goes up or down; as many shells for each of `guns`. false: it stands at its end
    bool turnRadius(const CommandAsset& asset, int by);
    bool to(const CommandAsset& asset, int dial, int notch);

    void show(const CommandAsset& asset, const std::vector<int>& stand, std::vector<ShownDial>& dials, std::string& cost) const;
    // In a few words, for the line of what he has in his hand: how far and how long, and whatever he has changed.
    std::string summary(const CommandAsset& asset, const std::vector<int>& stand, const std::vector<ShownDial>& dials) const;
    std::string wished(const CommandAsset& asset, const std::vector<int>& stand) const;         // both, of what somebody else has set; empty: nothing

    // Every one that he can turn, with all that it can be: "Radius", "30 - 100 m". Of the help.
    std::vector<std::pair<std::string, std::string>> ranges(const CommandAsset& asset) const;

    std::string search(const CommandAsset& asset, const std::vector<int>& stand) const;
    std::string stands(const CommandAsset& asset, const std::string& dial) const;      // the word at which that one stands now; empty: it has none         // how it looks: all around, one way, ...
    bool        cone(const CommandAsset& asset, const std::vector<int>& stand) const { return search(asset, stand) == "cone"; }
    double      scanLasts(const CommandAsset& asset, const std::vector<int>& stand) const;
    double      wide(const CommandAsset& asset, const std::vector<int>& stand) const;           // metres about the place

private:
    Text m_text;
    std::map<int, std::vector<int>> m_notches;  // CommandAsset::number: as he has left them
};

} // namespace modernmenu

#endif // MENU_MODERN_DIALS_H

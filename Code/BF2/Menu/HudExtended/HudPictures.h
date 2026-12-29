// [CHOSEN, not recovered] docs/hud-extended.md, hudBuilder.setGameTexture: some hundred pictures of the HUD have names that the program of 2005 has fixed, the
// icons of the map above all. This is which file of the mod stands for which of them. No engine here: Code/Tests/hud_extended.cpp.
#ifndef MENU_HUDEXTENDED_HUDPICTURES_H
#define MENU_HUDEXTENDED_HUDPICTURES_H

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

class Pictures
{
public:
    typedef std::function<bool(const std::string&)> There;

    // One picture, or with / at the end of both all that a folder holds. False: one of the two is a folder and the other is not.
    bool put(const std::string& name, const std::string& file)
    {
        const bool folder = !name.empty() && (name.back() == '/' || name.back() == '\\');
        if (name.empty() || file.empty() || folder != (file.back() == '/' || file.back() == '\\'))
            return false;
        if (folder)
            m_folders[plain(name)] = file;
        else
            m_files[plain(name)] = file;
        return true;
    }
    void forget() { m_files.clear(); m_folders.clear(); }
    bool any() const { return !m_files.empty() || !m_folders.empty(); }

    // The file for this name, or empty: a picture named by itself goes before its folder, the deeper folder before the other, and a folder stands only for what is in it.
    std::string of(const std::string& name, const There& there) const
    {
        const std::string wanted = plain(name);
        const auto        one = m_files.find(wanted);
        if (one != m_files.end())
            return one->second;
        for (size_t end = wanted.find_last_of('/'); end != std::string::npos; end = end ? wanted.find_last_of('/', end - 1) : std::string::npos)
        {
            const auto folder = m_folders.find(wanted.substr(0, end + 1));
            const std::string file = folder != m_folders.end() ? folder->second + wanted.substr(end + 1) + ".dds" : std::string();
            if (!file.empty() && there(file))
                return file;
        }
        return std::string();
    }

    // "Ingame\Minimap\map_Mask.tga" is "ingame/minimap/map_mask": the program says .tga where the file is .dds.
    static std::string plain(const std::string& name)
    {
        std::string out = withoutEnding(name);
        for (char& one : out)
            one = one == '\\' ? '/' : one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
        return out.compare(0, 17, "menu/hud/texture/") == 0 ? out.substr(17) : out;     // some of them it names from the root on
    }

private:
    static std::string withoutEnding(const std::string& name)
    {
        const size_t dot = name.find_last_of('.'), folder = name.find_last_of("/\\");
        return dot != std::string::npos && (folder == std::string::npos || dot > folder) ? name.substr(0, dot) : name;
    }

    std::map<std::string, std::string> m_files, m_folders;
};

std::string pictureInstead(const char* name);            // for the HUD that is there now (HudExtended.cpp)

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDPICTURES_H

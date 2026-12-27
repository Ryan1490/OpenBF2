// [CHOSEN, not recovered] See ModernMenuHeard.h.
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32)

#include "ModernMenuHeard.h"

#include "../../Game/Functions/ModLog.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../IO/File/FileManager.h"
#include "../../Sound/BfSound.h"

#include <set>
#include <sstream>

namespace dice {
namespace hfe {
namespace modern {
namespace heard {
namespace {

std::string trimmed(const std::string& text)
{
    const std::size_t from = text.find_first_not_of(" \t");
    return from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(" \t") - from + 1);
}

} // anonymous namespace

std::string known(const std::string& name, double volume, bool loops)
{
    if (name.empty() || name == "none" || !g_bfSound || graphics::levelLoading())       // the sounds of the level are being read then, by the same thread
        return std::string();
    const bool file = name.find_first_of("./\\") != std::string::npos;
    const std::string called = file ? (loops ? "openbf2~" : "openbf2:") + name : name;
    static std::set<std::string> s_asked;       // once: it is there from then on, or it is not
    if (!g_bfSound->getSound(called) && s_asked.insert(called).second)
    {
        std::string lost;
        std::istringstream all(file ? name : std::string());
        for (std::string one; std::getline(all, one, ',');)
            if (!io::fileManager || !io::fileManager->fileExists(trimmed(one)))
                lost += (lost.empty() ? "" : ", ") + trimmed(one);
        if (file && lost.empty())
            g_bfSound->addMenuSound(called, name, static_cast<float>(volume), loops);
        else
            modlog::wrong("Menu/Pages: %s", ("there is no sound " + (file ? lost : name)).c_str());
    }
    return g_bfSound->getSound(called) ? called : std::string();
}

void play(const std::string& name, double volume)
{
    const std::string called = known(name, volume);
    if (!called.empty())
        g_bfSound->playSound(called);
}

void begin(const std::string& name, double volume)
{
    const std::string called = known(name, volume, true);
    if (!called.empty())
        g_bfSound->playSound(called);
}

void end(const std::string& name)
{
    const std::string called = known(name, 0.0, true);
    if (!called.empty())
        g_bfSound->stopSound(called);
}

} // namespace heard
} // namespace modern
} // namespace hfe
} // namespace dice

#endif

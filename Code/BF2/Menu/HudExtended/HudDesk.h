// [CHOSEN, not recovered] docs/hud-extended.md, "Sounds".
#ifndef MENU_HUDEXTENDED_HUDDESK_H
#define MENU_HUDEXTENDED_HUDDESK_H

#include <map>
#include <string>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

// Who may be heard now: a sound does not begin again right after itself, and none begins while a graver one is heard. No engine here: Code/Tests/hud_extended.cpp.
class Desk
{
public:
    // False: it is left out. Else it has begun.
    bool begin(const std::string& sound, int rank, double gap, double now)
    {
        for (const auto& one : m_heard)
            if (one.first > rank && one.second > now)
                return false;
        const auto there = m_last.find(sound);
        if (there != m_last.end() && now >= there->second && now - there->second < gap)
            return false;
        m_last[sound] = now;
        return true;
    }
    // Something of this rank is heard until then at the least.
    void heard(int rank, double until) { double& there = m_heard[rank]; there = there < until ? until : there; }
    void forget() { m_last.clear(); m_heard.clear(); }

private:
    std::map<std::string, double> m_last;
    std::map<int, double>         m_heard;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDDESK_H

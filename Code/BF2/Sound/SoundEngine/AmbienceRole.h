// [CHOSEN, not recovered] Ryan1490/OpenBF2#21. Classification runs at load time only.
#ifndef SOUND_AMBIENCEROLE_H
#define SOUND_AMBIENCEROLE_H

#include <string>
#include <cstring>

namespace dice { namespace hfe { namespace ambience {

// Only Ambience uses the three bits otherwise reserved for the explosion sub level.
enum Control : unsigned { Preserve, Wildlife, Insects, MapWind, Leaves };

inline Control control(const std::string& role) {
    if (role == "wildlife" || role == "birds") return Wildlife;
    if (role == "insects") return Insects;
    if (role == "wind") return MapWind;
    if (role == "vegetation") return Leaves;
    return Preserve;
}

// Require an isolated subject. A place name, a second subject or an unknown
// modifier can indicate a premixed bed. Directory names are not evidence.
inline const char* subject(const std::string& word) {
    if (word=="bird" || word=="birds" || word=="birdsong" || word=="gulls") return "birds";
    if (word=="wildlife" || word=="fauna") return "wildlife";
    if (word=="insect" || word=="insects" || word=="cricket" || word=="crickets" || word=="cicadas") return "insects";
    if (word=="wind" || word=="breeze") return "wind";
    if (word=="leaves" || word=="foliage" || word=="vegetation") return "vegetation";
    if (word=="water" || word=="waves" || word=="waterfall" || word=="river" || word=="surf") return "water";
    if (word=="factory" || word=="machine" || word=="industry" || word=="generator") return "industry";
    if (word=="firesmoke" || word=="fire" || word=="flames") return "fire";
    if (word=="rain" || word=="thunder" || word=="storm" || word=="snow" || word=="weather") return "weather";
    if (word=="battle" || word=="war" || word=="battlefield") return "battle";
    if (word=="interior" || word=="indoor" || word=="indoors" || word=="room") return "interior";
    return nullptr;
}

inline const char* single(const std::string& path) {
    const auto start = path.find_last_of("/\\") + 1;
    const auto dot = path.rfind('.');
    const auto end = dot < start || dot == std::string::npos ? path.size() : dot;
    const char* found = nullptr;
    for (auto i = start; i < end;) {
        if (path[i] < 'a' || path[i] > 'z') {
            if (!std::strchr("0123456789_- .", path[i])) return "bed";
            ++i;
            continue;
        }
        auto first = i++;
        while (i < end && path[i] >= 'a' && path[i] <= 'z') ++i;
        const std::string word = path.substr(first, i - first);
        if (word == "loop" || word == "amb" || word == "ambient" || word == "stereo" || word == "mono") continue;
        if (found || !(found = subject(word))) return "bed";
    }
    return found ? found : "bed";
}

// The classifier supplies a comma-separated lower-case list. A playlist is
// controlled as one template only if every alternative has the same role.
inline const char* infer(const std::string& files, bool loop) {
    const char* role = nullptr;
    for (std::size_t i = 0;;) {
        const auto end = files.find(',', i);
        const char* item = single(files.substr(i, end - i));
        if (role && std::strcmp(role, item) != 0) return "bed";
        role = item;
        if (end == std::string::npos) break;
        i = end + 1;
    }
    // One-shot sounds can be synchronised with a particle or an animation.
    return !loop && control(role) != Preserve ? "event" : role;
}

} } }
#endif

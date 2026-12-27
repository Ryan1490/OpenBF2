// [CHOSEN, not recovered] Ryan1490/OpenBF2#15. Resolved once while loading the graph.
#ifndef SOUND_SOUNDPROFILE_H
#define SOUND_SOUNDPROFILE_H

#include "SoundEngine/SoundCategory.h"
#include <cstdlib>
#include <cerrno>

namespace dice { namespace hfe { namespace soundmix {

struct Role { const char* name; int family; };

inline const Role* namedRole(const std::string& value) {
    static const Role names[] = {
        {"pistol",Weapon}, {"smg",Weapon}, {"assault-rifle",Weapon}, {"sniper",Weapon},
        {"shotgun",Weapon}, {"lmg",Weapon}, {"hmg",Heavy}, {"minigun",Heavy},
        {"autocannon",Cannon}, {"tank-gun",Cannon}, {"artillery",Cannon},
        {"grenade-launcher",Launcher}, {"rocket",Launcher}, {"missile",Launcher},
        {"grenade",Explosion}, {"shell",Explosion}, {"missile-blast",Explosion},
        {"bomb",Explosion}, {"destruction",Explosion}, {"engine",Vehicle},
        {"flyby",Vehicle}, {"rotor",Heli}, {"tracks",Tank}, {"turret",Vehicle},
        {"wheels",Vehicle}, {"incoming",Projectile}, {"reload",Handling},
        {"wildlife",Ambience}, {"wind",Ambience}, {"rain",Ambience}, {"zone",Ambience},
        {"bed",Ambience}, {"interior",Ambience}, {"birds",Ambience}, {"insects",Ambience},
        {"vegetation",Ambience}, {"water",Ambience}, {"industry",Ambience}, {"fire",Ambience},
        {"weather",Ambience}, {"battle",Ambience}, {"event",Ambience}
    };
    for (const Role& role : names) if (value == role.name) return &role;
    return nullptr;
}

struct Profile {
    const Role* role = nullptr;
    float gain = -1, range = -1, bass = -1;
    int category = -1;
    unsigned invalid = 0;
    bool compatible(int family) const {
        return role && (role->family == family ||
            (role->family == Vehicle && family >= Jet && family <= Vehicle) ||
            (role->family == Tank && family == Apc));
    }
    struct Resolved {
        int family;
        const Role* role;
        float gain, range, sub;
    };
    Resolved resolve(int automatic, bool spatial, int forced=-1, float level=-1, float reach=-1) const {
        const int family = forced>=0 ? forced : category>=0 ? category : automatic;
        return {family, compatible(family) ? role : nullptr,
                level>=0 ? level : gain>=0 ? gain : 1.0f,
                reach>=0 ? reach : spatial && range>=0 ? range : 1.0f,
                spatial && family==Explosion ? bass : -1.0f};
    }
    static void normalize(std::string& s) {
        for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    }
    void setCategory(std::string text) {
        normalize(text);
        int next = -1;
        if (text != "auto") {
            for (next=0; next<CategoryCount && text!=categoryName(next); ++next) {}
            if (next == CategoryCount) { invalid |= 1; return; }
        }
        invalid &= ~1u;
        category = next;
    }
    void setRole(std::string text) {
        normalize(text);
        const Role* next = namedRole(text);
        if (!next && text!="auto") { invalid |= 2; return; }
        invalid &= ~2u;
        role = next;
    }
    void number(std::string text, float& field, float low, float high, unsigned bit) {
        normalize(text);
        float value = -1;
        if (text != "auto") {
            char* end = nullptr;
            errno = 0;
            value = std::strtof(text.c_str(), &end);
            if (end == text.c_str() || *end || errno == ERANGE || !std::isfinite(value)
                    || value < low || value > high) {
                invalid |= bit;
                return;
            }
        }
        invalid &= ~bit;
        field = value;
    }
    void setGain(std::string v) { number(v,gain,0,4,4); }
    void setRange(std::string v) { number(v,range,0.25f,4,8); }
    void setBass(std::string v) { number(v,bass,0,1,16); }
    std::string getCategory() const { return category<0 ? "auto" : categoryName(category); }
    std::string getRole() const { return role ? role->name : "auto"; }
    std::string getGain() const { return gain<0 ? "auto" : std::to_string(gain); }
    std::string getRange() const { return range<0 ? "auto" : std::to_string(range); }
    std::string getBass() const { return bass<0 ? "auto" : std::to_string(bass); }
};

// Hints, never family overrides. No calibration based on a mod's damage scale.
struct Shot {
    int rpm=0, capacity=0, batch=0;
    float velocity=0;
    bool carried=false, automatic=false, burst=false, tank=false;
    bool guided=false, accelerates=false, explosive=false;
    const char* role(int family) const {
        if (family==Launcher && explosive) {
            if (guided) return "missile";
            if (accelerates) return "rocket";
            if (carried && velocity>0 && velocity<180) return "grenade-launcher";
        }
        if (family==Cannon && !carried && explosive) {
            if (automatic && rpm>=120) return "autocannon";
            if (tank && rpm>0 && rpm<=45 && velocity>=300) return "tank-gun";
        }
        if (explosive || guided || accelerates || rpm<=0 || velocity<=0) return nullptr;
        if (family==Heavy && !carried && automatic)
            return rpm>=2000 ? "minigun" : rpm>=300 ? "hmg" : nullptr;
        if (family!=Weapon || !carried || capacity<=0) return nullptr;
        if (batch>=4 && velocity<650) return "shotgun";
        if (batch>1) return nullptr;
        if (automatic || burst) {
            if (rpm<350) return nullptr;
            if (capacity>=60 && velocity>=550) return "lmg";
            if (capacity>=20 && capacity<=50 && velocity<=475) return "smg";
            if (capacity>=20 && capacity<=45 && velocity>=600) return "assault-rifle";
        } else if (capacity<=18) {
            if (capacity<=10 && velocity>=700 && rpm<=100) return "sniper";
            if (velocity<=450 && rpm>=150) return "pistol";
        }
        return nullptr;
    }
};

} } }
#endif

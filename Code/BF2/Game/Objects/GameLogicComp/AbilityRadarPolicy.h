// [CHOSEN, not recovered] Ryan1490/OpenBF2#13. Server-side radar rules.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace dice { namespace hfe { namespace world { namespace radar {

enum Kind { Unknown, Infantry, Tank, APC, LightVehicle, Artillery, MobileAA, StationaryWeapon,
            Helicopter, Aircraft, Drone, Boat, Ship, LandOther, AirOther, SeaOther };
enum Mode { Continuous, Pulse, Rotating, Sector, Fixed };
enum Activation { Automatic, Occupied, SeatOccupied, Driver, Always, Equipped, Deployed };
enum Trigger { Auto, Launch, Impact, Rest, Sticky };
enum Scope { Local, Crew, Squad, Team, Commander, Internal };
enum Seats { All, DriverOnly, Passengers, ById };
enum class Occlusion { None, Terrain, Static, Full, Optical };
// [CHOSEN, not recovered] Ryan1490/OpenBF2#20. The volume is independent of scan timing.
enum class Shape { Cylinder, Sphere, Cone, Sector };
enum class RangeMode { Horizontal, Spherical, Automatic };
enum class AltitudeMode { Ground, Relative, SeaLevel };
// What a finding tells of the direction: nothing, where he goes, or where he looks, as the drone of the original game does.
enum class Tells { None, Moving, Facing };

inline Kind classify(int hud, int type, int category)
{
    static const Kind types[] = {Tank, APC, Helicopter, LightVehicle, Aircraft, MobileAA, Boat};
    if (hud >= 0 && hud < 7) return types[hud];
    switch (type)
    {
    case 0: case 1: return Tank;
    case 2: return Artillery;
    case 3: return APC;
    case 4: return LightVehicle;
    case 5: case 6: case 7: case 16: return Aircraft;
    case 9: return StationaryWeapon;
    case 10: case 11: case 12: return Ship;
    case 14: case 21: return Boat;
    case 22: case 23: return Helicopter;
    }
    return category == 0 ? LandOther : category == 1 ? SeaOther :
           category == 2 ? AirOther : category == 3 ? Helicopter : Unknown;
}

inline std::string lower(std::string value)
{
    for (char& c : value)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}

inline Kind kind(const std::string& word)
{
    static const char* const names[] = {"", "infantry", "tank", "apc", "lightvehicle",
        "artillery", "mobileaa", "stationaryweapon", "helicopter", "aircraft", "drone", "boat", "ship"};
    for (int i = Infantry; i <= Ship; ++i)
        if (word == names[i]) return static_cast<Kind>(i);
    return Unknown;
}

struct Filter
{
    unsigned mask = 0;
    std::vector<std::string> names;

    void add(const std::string& word)
    {
        if (kind(word)) mask |= 1u << kind(word);
        else if (word == "vehicles") mask |= ~(1u << Infantry | 1u << StationaryWeapon);
        else if (word == "ground") mask |= (1u << LandOther) | ((1u << (StationaryWeapon + 1)) - 2);
        else if (word == "air") mask |= 1u << Aircraft | 1u << Helicopter | 1u << Drone | 1u << AirOther;
        else if (word == "naval") mask |= 1u << Boat | 1u << Ship | 1u << SeaOther;
        else names.push_back(word);
    }
    bool matches(Kind k, const std::string& model) const
    {
        return (mask & (1u << k)) != 0 || std::find(names.begin(), names.end(), model) != names.end();
    }
};

struct Bound
{
    std::map<Kind, double> values;
    double get(Kind k, double fallback) const
    {
        auto it = values.find(k);
        if (it == values.end()) it = values.find(Unknown);
        return it == values.end() ? fallback : it->second;
    }
};

// Where somebody goes, by where he has been found: two findings have to be two metres apart, for places are told in quarters of one. Who stands keeps the last of it.
struct Course
{
    float x = 0, z = 0, turn = 0;       // radians from north, clockwise
    bool begun = false, known = false;
    void found(float nowX, float nowZ)
    {
        const float right = nowX - x, ahead = nowZ - z;
        if (begun && right*right + ahead*ahead < 4.f) return;
        if (begun)
        {
            turn = std::atan2(right, ahead);
            known = true;
        }
        x = nowX;
        z = nowZ;
        begun = true;
    }
};

template<class T>
inline bool selectOption(T& out, const std::string& word, const char* list)
{
    std::istringstream names(list);
    std::string name;
    for (int i = 0; names >> name; ++i)
        if (word == name) { out = static_cast<T>(i); return true; }
    return false;
}

// [CHOSEN, not recovered] Ryan1490/OpenBF2#14. Resource names stay on this machine.
struct Art
{
    std::map<std::string, std::string> textures;
    float fade = .5f, flash = .15f, pulse = .4f, trail = .25f;
    bool set(bool texture, std::string word, const std::string& value)
    {
        word = lower(word);
        if (value.empty() || value.size() > 255 || value.find_first_of("\r\n\"") != std::string::npos) return false;
        if (texture)
        {
            if (value.find("..") != std::string::npos || value.find(':') != std::string::npos ||
                value.front() == '/' || value.front() == '\\') return false;
            if (!kind(word) && word != "background" && word != "grid" && word != "range" &&
                word != "mask" && word != "selected" && word != "offscreen" &&
                word != "border" && word != "trail" && word != "contactglow" &&
                word != "center" && word != "sweep" && word != "pulse" && word != "contact") return false;
            textures[word] = value;
            return true;
        }
        char* end = nullptr;
        const float seconds = std::strtof(value.c_str(), &end);
        if (*end || end == value.c_str() || !std::isfinite(seconds) || seconds < 0) return false;
        if (word == "contactfade") fade = seconds;
        else if (word == "contactflash") flash = seconds;
        else if (word == "sweeptrail") trail = seconds;
        else if (word == "pulse") pulse = seconds;
        else return false;
        return true;
    }
};

inline unsigned toneId(const std::string& name)
{
    if (name.empty()) return 0;
    unsigned value = 2166136261u;
    for (unsigned char c : name) value = (value ^ c) * 16777619u;
    return value;
}

struct Policy
{
    Art art;
    std::string sound, loop, powerSound, pulseSound, lostSound, failureSound;
    double soundCooldown = .5;
    Mode mode = Rotating;
    Shape shape = Shape::Cylinder;
    RangeMode rangeMode = RangeMode::Automatic;
    AltitudeMode altitudeMode = AltitudeMode::Ground;
    double beamWidth = 15;
    Activation activation = Automatic;
    Scope share = Local;
    Seats seats = All;
    Trigger deploy = Auto;
    bool detectProne = true;
    bool aiTarget = false;
    Occlusion occlusion = Occlusion::None;
    bool requiresEngine = false, requiresPower = false;
    std::string damagePart;
    double damagedRange = 1, damagedSweep = 1;
    double sweepPeriod(bool damaged) const { return period * (damaged ? damagedSweep : 1.); }
    double startup = 0, duration = 0, memory = 5, period = 3, horizontal = 360, vertical = 180;
    double wave = 0;                        // of a period: so long a pulse takes to the edge, and finds each on its way there. 0: everybody at once
    double restSpeed = .3, restTime = .5;
    unsigned maximum = 8;
    std::string id;
    Filter include, exclude;
    Bound speed, low, high;
    Bound direction;                        // Tells, by class
    std::vector<int> ids;

    bool configure(const std::string& key, const std::string& input)
    {
        if (key == "radarMapEffect" || key == "radarMapTexture")
        {
            const auto space = input.find(' ');
            return space != std::string::npos && art.set(key == "radarMapTexture", input.substr(0, space), input.substr(space+1));
        }
        if (input.empty() || input.size() > 1024 ||
            input.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.,-+ /") != std::string::npos)
            return false;
        std::istringstream in(lower(input));
        std::string word, extra, tail;
        if (!(in >> word)) return false;
        if (key == "radarTargets" || key == "radarExcludeTarget")
        {
            if (key == "radarTargets") include = Filter();
            Filter& f = key == "radarTargets" ? include : exclude;
            do { f.add(word); } while (in >> word);
            return true;
        }
        Bound* bound = key == "radarMinSpeed" ? &speed : key == "radarMinAltitude" ? &low :
                       key == "radarMaxAltitude" ? &high : key == "radarDirection" ? &direction : nullptr;
        Kind k = Unknown;
        if (in >> extra)
        {
            if (!bound || !(k = kind(word)) || (in >> tail)) return false;
            word = extra;
        }
        if (key == "radarId")
        {
            if (word == "root" || word == "all" || word == "auto") return false;
            id = word;
            return true;
        }
        if (key == "radarPowerSound") { powerSound = input; return true; }
        if (key == "radarPulseSound") { pulseSound = input; return true; }
        if (key == "radarLostSound") { lostSound = input; return true; }
        if (key == "radarFailureSound") { failureSound = input; return true; }
        if (key == "radarSound") { sound = input; return true; }
        if (key == "radarLoopSound") { loop = lower(input); return true; }
        if (key == "radarMode") return selectOption(mode, word, "continuous pulse rotating sector fixed");
        if (key == "radarShape") return selectOption(shape, word, "cylinder sphere cone sector");
        if (key == "radarRangeMode") return selectOption(rangeMode, word, "horizontal spherical");
        if (key == "radarAltitudeMode") return selectOption(altitudeMode, word, "ground relative sealevel");
        if (key == "radarOcclusion") return selectOption(occlusion, word, "none terrain static full optical");
        if (key == "radarRequiresEngine") { requiresEngine = word == "1"; return requiresEngine || word == "0"; }
        if (key == "radarRequiresPower") { requiresPower = word == "1"; return requiresPower || word == "0"; }
        if (key == "radarDamagePart")
        {
            for (const char* name : {"Armor","Engine","Rotation","Elevation","Steering","Transmission","Aero","Electric"})
                if (word == lower(name)) { damagePart = name; return true; }
            return false;
        }
        if (key == "radarShare") return selectOption(share, word, "local crew squad team commander none");
        if (key == "radarActivation") return selectOption(activation, word, "auto occupied seatoccupied driver always equipped deployed");
        if (key == "radarDeployOn") return selectOption(deploy, word, "auto launch impact rest sticky");
        if (key == "radarSeats")
        {
            ids.clear();
            if (selectOption(seats, word, "all driver passengers")) return true;
            if (word.back() == ',') return false;
            std::istringstream list(word);
            while (std::getline(list, extra, ','))
            {
                if (extra.empty() || extra.size() > 9 || extra.find_first_not_of("0123456789") != std::string::npos) return false;
                ids.push_back(std::atoi(extra.c_str()));
            }
            seats = ById;
            return !ids.empty();
        }
        if (key == "radarDetectProne") { detectProne = word == "1"; return detectProne || word == "0"; }
        if (key == "radarAITarget") { aiTarget = word == "1"; return aiTarget || word == "0"; }
        if (bound == &direction)
        {
            Tells how = Tells::None;
            if (!selectOption(how, word, "none moving facing")) return false;
            direction.values[k] = static_cast<int>(how);
            return true;
        }
        char* end = nullptr;
        const double value = std::strtod(word.c_str(), &end);
        if (*end || !std::isfinite(value)) return false;
        if (bound)
        {
            if (bound == &speed && value < 0) return false;
            bound->values[k] = value;
            return true;
        }
        if (value < 0) return false;
        if (key == "radarStartupTime") startup = value;
        else if (key == "radarActiveTime") duration = value;
        else if (key == "radarRestSpeed") restSpeed = value;
        else if (key == "radarRestTime") restTime = value;
        else if (key == "radarMaxDeployed" && value <= 8 && std::floor(value) == value)
            maximum = value ? unsigned(value) : 8;
        else if (key == "radarSoundCooldown") soundCooldown = value;
        else if (key == "radarContactTime") memory = value;
        else if (key == "radarPulseWave" && value <= 1) wave = value;
        else if (key == "radarSweepTime" && value > 0 && std::isfinite(value*damagedSweep) && value*damagedSweep > 0) period = value;
        else if (key == "radarDamagedRangeFactor" && value <= 1) damagedRange = value;
        else if (key == "radarDamagedSweepFactor" && value > 0 && std::isfinite(value*period) && value*period > 0) damagedSweep = value;
        else if (key == "radarHorizontalAngle" && value > 0 && value <= 360) horizontal = value;
        else if (key == "radarBeamWidth" && value > 0 && value <= 360) beamWidth = value;
        else if (key == "radarVerticalAngle" && value > 0 && value <= 180) vertical = value;
        else return false;
        return true;
    }

    bool accepts(Kind k, const std::string& name) const
    {
        const bool defaults = !include.mask && include.names.empty();
        return !exclude.matches(k, name) && (defaults ? k != StationaryWeapon : include.matches(k, name));
    }

    // `usual`: where the mod says nothing
    Tells tells(Kind k, Tells usual) const { return static_cast<Tells>(static_cast<int>(direction.get(k, static_cast<int>(usual)))); }

    bool motion(Kind k, bool prone, double velocity, double altitude) const
    {
        return (detectProne || !prone) && velocity >= speed.get(k, 0) &&
            ((low.values.empty() && high.values.empty()) ||
             (altitude >= low.get(k, -HUGE_VAL) && altitude <= high.get(k, HUGE_VAL)) ||
             (!low.values.count(k) && !low.values.count(Unknown) && !high.values.count(k) && !high.values.count(Unknown)));
    }

    bool permits(bool owner, bool aboard, bool driver, int seat, int squad, int operatorSquad, bool commander) const
    {
        // Caller has already checked life, spectator status and team.
        if (aboard && ((seats == DriverOnly && !driver) || (seats == Passengers && driver) ||
            (seats == ById && std::find(ids.begin(), ids.end(), seat) == ids.end()))) return false;
        return share == Team || (share == Local && owner) || (share == Crew && aboard) ||
            (share == Commander && commander) ||
            (share == Squad && (owner || (squad > 0 && squad == operatorSquad)));
    }

    // [CHOSEN, not recovered] #20. Resolve defaults after parsing all properties.
    bool spherical() const
    {
        return rangeMode == RangeMode::Spherical ||
               (rangeMode == RangeMode::Automatic && (shape == Shape::Sphere || shape == Shape::Cone));
    }

    double aperture() const
    {
        return shape == Shape::Cone ? (std::min)(horizontal, 180.) : horizontal;
    }

    // Input is the target displacement in the antenna's local frame.
    // `reach`: how far it looks, for the wave of a pulse.
    bool illuminated(double right, double up, double front, double elapsed, double previous, bool damaged, double reach = 0) const
    {
        constexpr double deg = 57.29577951308232;
        if (!std::isfinite(right) || !std::isfinite(up) || !std::isfinite(front)) return false;
        if (shape == Shape::Cone && std::atan2(std::hypot(right, up), front)*deg > aperture()*.5)
            return false;
        if (mode == Pulse && wave > 0 && reach > 0)
        {
            if (std::abs(std::atan2(right, front)*deg) > aperture()*.5 || std::abs(std::atan2(up, std::hypot(right, front))*deg) > vertical*.5) return false;
            const double every = sweepPeriod(damaged), later = every * wave * (std::min)(1., std::hypot(right, front) / reach);
            return elapsed >= later && std::floor((elapsed - later) / every) > (previous < later ? -1. : std::floor((previous - later) / every));
        }
        return beam(std::atan2(right, front)*deg, std::atan2(up, std::hypot(right, front))*deg,
                    elapsed, previous, damaged);
    }

    bool beam(double azimuth, double elevation, double elapsed, double previous, bool damaged = false) const
    {
        const double span = aperture();
        const double half = span * .5;
        if (std::abs(azimuth) > half || std::abs(elevation) > vertical * .5) return false;
        if (mode == Continuous) return true;
        if (mode == Fixed) return std::abs(azimuth) <= beamWidth * .5;
        if (previous < 0 && mode == Pulse) return true;
        const double start = (std::max)(0., previous);
        const double interval = sweepPeriod(damaged);
        if (elapsed - start >= interval) return true;
        const double step = (elapsed - start) / interval;
        const double from = std::fmod(start, interval) / interval;
        if (mode == Pulse) return from + step >= 1.;
        const double fraction = (azimuth + half) / span;
        const double margin = .5 * (std::min)(beamWidth, span) / span;
        if (mode == Rotating && span < 360.)
        {
            // A partial sweep jumps back to its start. The two edges are not adjacent.
            const double end = from + step;
            return (fraction + margin >= from && fraction - margin <= end) ||
                   (end >= 1. && fraction - margin <= end - 1.);
        }
        // Invert the triangular sweep at both crossings, including a reversal inside the step.
        auto crosses = [&](double phase, double radius) {
            double distance = phase - from;
            if (distance < -radius) distance += 1.;
            return distance <= step + radius || distance >= 1. - radius;
        };
        return mode == Rotating ? crosses(fraction, margin) :
            crosses(fraction * .5, margin * .5) || crosses(1. - fraction * .5, margin * .5);
    }
};

struct Cycle
{
    double since = -1, previous = -1;
    int team = 0;
    bool active(const Policy& p, int camp, bool eligible, double now)
    {
        if (!eligible || camp <= 0) { *this = Cycle(); return false; }
        if (since < 0 || camp != team) { since = now; team = camp; previous = -1; }
        const double t = now - since - p.startup;
        return t >= 0 && (!p.duration || t < p.duration);
    }
};

}}}} // dice::hfe::world::radar

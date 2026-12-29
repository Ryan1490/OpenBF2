// [CHOSEN, not recovered] See CameraBook.h.
#include "CameraBook.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace cameras {

namespace {

const double kDegree = 3.14159265358979323846 / 180.0;

bool number(const std::string& word, float& out)
{
    char*        end = 0;
    const double value = std::strtod(word.c_str(), &end);
    if (word.empty() || !end || *end || !(value > -1.0e6 && value < 1.0e6))
        return false;
    out = static_cast<float>(value);
    return true;
}

// 1/2/3, as the game writes a place.
bool numbers(const std::string& word, float* out, int count)
{
    std::size_t from = 0;
    for (int i = 0; i < count; ++i)
    {
        const std::size_t to = i + 1 < count ? word.find('/', from) : word.size();
        if (to == std::string::npos || !number(word.substr(from, to - from), out[i]))
            return false;
        from = to + 1;
    }
    return true;
}

float within(float value, float least, float most) { return std::max(least, std::min(most, value)); }

struct Rule
{
    const char* line;
    int         least, most;
    const char* wants;
};
const Rule kRules[] = {
    { "camera.add", 1, 1, "a name" },
    { "camera.place", 1, 1, "right/up/ahead in metres" },
    { "camera.turn", 1, 1, "right/up/leaning in degrees" },
    { "camera.field", 1, 1, "degrees, 5 to 150" },
    { "camera.sweep", 1, 2, "degrees to either side, and seconds there and back" },
    { "camera.reach", 1, 1, "metres, 20 to 2000" },
    { "camera.side", 1, 1, "any or own" },
    { "camera.vision", 1, 1, "day, night, thermal, thermalBlack or fusion" },
    { "camera.look", 1, 4, "lens, grain, lines, grey, 0 to 1" },
    { "screen.add", 1, 1, "a name" },
    { "screen.place", 1, 1, "right/up/ahead in metres" },
    { "screen.turn", 1, 1, "right/up/leaning in degrees" },
    { "screen.size", 1, 1, "width/height in metres" },
    { "screen.cameras", 1, 10, "the names of cameras" },
    { "screen.layer", 1, 1, "the name of a layer of the HUD" },
    { "screen.every", 1, 1, "seconds from one camera to the next" },
    { "screen.range", 1, 1, "metres, 2 to 200" },
    { "screen.light", 1, 1, "0 to 4" },
    { "screen.rate", 1, 1, "pictures in a second, 1 to 60" },
    { "screen.dots", 2, 2, "across and down, 64 to 1024" },
};

struct Turn { double m[3][3]; };                    // rows right, up, ahead

// To the right, then up, then leaning to the right, each in degrees.
Turn turned(const float* turn)
{
    const double yaw = turn[0] * kDegree, pitch = turn[1] * kDegree, roll = turn[2] * kDegree;
    const double cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch), cr = std::cos(roll), sr = std::sin(roll);
    const double right[3] = { cy, 0.0, -sy }, ahead[3] = { sy * cp, sp, cy * cp }, up[3] = { -sy * sp, cp, -cy * sp };
    Turn         out;
    for (int i = 0; i < 3; ++i)
    {
        out.m[0][i] = right[i] * cr - up[i] * sr;
        out.m[1][i] = up[i] * cr + right[i] * sr;
        out.m[2][i] = ahead[i];
    }
    return out;
}

} // anonymous namespace

std::string small(const std::string& text)
{
    std::string out = text;
    for (char& one : out)
        if (one >= 'A' && one <= 'Z')
            one = static_cast<char>(one + 32);
    return out;
}

const std::vector<std::string>& CameraBook::lines()
{
    static const std::vector<std::string> s_lines = [] {
        std::vector<std::string> all;
        for (const Rule& one : kRules)
            all.push_back(one.line);
        return all;
    }();
    return s_lines;
}

bool CameraBook::says(const std::string& model, const std::string& line, const std::vector<std::string>& words, std::string& complaint)
{
    const Rule* rule = 0;
    for (const Rule& one : kRules)
        if (line == one.line)
            rule = &one;
    if (!rule)
        return complaint = "there is no line " + line, false;
    if (static_cast<int>(words.size()) < rule->least || static_cast<int>(words.size()) > rule->most)
        return complaint = std::string("it wants ") + rule->wants, false;
    const std::string what = line.substr(line.find('.') + 1);
    const bool        ofCamera = line.compare(0, 7, "camera.") == 0;
    const auto        there = m_models.find(small(model));
    const auto        wrong = [&]() { return complaint = std::string("it wants ") + rule->wants, false; };
    if (what == "add")
    {
        Model& mine = m_models[small(model)];
        if (ofCamera)
        {
            for (const Lens& one : mine.lenses)
                if (small(one.name) == small(words[0]))
                    return complaint = "there is a camera " + words[0] + " on it already", false;
            Lens lens;
            lens.name = words[0];
            mine.lenses.push_back(lens);
            return true;
        }
        for (const Display& one : mine.displays)
            if (small(one.name) == small(words[0]))
                return complaint = "there is a screen " + words[0] + " on it already", false;
        Display display;
        display.name = words[0];
        mine.displays.push_back(display);
        return true;
    }
    if (there == m_models.end() || (ofCamera ? there->second.lenses.empty() : there->second.displays.empty()))
        return complaint = std::string("ObjectTemplate.") + (ofCamera ? "camera" : "screen") + ".add comes first", false;
    float value = 0.0f, several[4] = {};
    if (ofCamera)
    {
        Lens& lens = there->second.lenses.back();
        if (what == "place")
            return numbers(words[0], several, 3) ? (std::copy(several, several + 3, lens.place), true) : wrong();
        if (what == "turn")
            return numbers(words[0], several, 3) ? (std::copy(several, several + 3, lens.turn), true) : wrong();
        if (what == "side")
        {
            if (small(words[0]) != "any" && small(words[0]) != "own")
                return wrong();
            lens.ownSide = small(words[0]) == "own";
            return true;
        }
        if (what == "vision")
        {
            const std::string kind = small(words[0]);
            if (kind != "day" && kind != "night" && kind != "thermal" && kind != "thermalblack" && kind != "fusion")
                return wrong();
            lens.vision = kind == "day" ? std::string() : kind;
            return true;
        }
        if (what == "look")
        {
            float* const all[] = { &lens.lens, &lens.grain, &lens.lines, &lens.grey };
            for (std::size_t i = 0; i < words.size(); ++i)
                if (!number(words[i], several[i]))
                    return wrong();
            for (std::size_t i = 0; i < words.size(); ++i)
                *all[i] = within(several[i], 0.0f, 1.0f);
            return true;
        }
        if (!number(words[0], value))
            return wrong();
        if (what == "field")
            lens.field = within(value, 5.0f, 150.0f);
        else if (what == "reach")
            lens.reach = within(value, 20.0f, 2000.0f);
        else
        {
            float seconds = lens.every;
            if (words.size() > 1 && !number(words[1], seconds))
                return wrong();
            lens.sweep = within(value, 0.0f, 180.0f);
            lens.every = within(seconds, 1.0f, 600.0f);
        }
        return true;
    }
    Display& display = there->second.displays.back();
    if (what == "place")
        return numbers(words[0], several, 3) ? (std::copy(several, several + 3, display.place), true) : wrong();
    if (what == "turn")
        return numbers(words[0], several, 3) ? (std::copy(several, several + 3, display.turn), true) : wrong();
    if (what == "size")
    {
        if (!numbers(words[0], several, 2) || several[0] <= 0.0f || several[1] <= 0.0f)
            return wrong();
        display.width = within(several[0], 0.02f, 60.0f);
        display.height = within(several[1], 0.02f, 60.0f);
        return true;
    }
    if (what == "cameras")
        return display.cameras = words, true;
    if (what == "layer")
        return display.layer = words[0], true;
    if (what == "dots")
    {
        if (!number(words[0], several[0]) || !number(words[1], several[1]))
            return wrong();
        display.wide = static_cast<int>(within(several[0], 64.0f, 1024.0f));
        display.high = static_cast<int>(within(several[1], 64.0f, 1024.0f));
        return true;
    }
    if (!number(words[0], value))
        return wrong();
    if (what == "every")
        display.every = within(value, 0.5f, 3600.0f);
    else if (what == "range")
        display.range = within(value, 2.0f, 200.0f);
    else if (what == "light")
        display.light = within(value, 0.0f, 4.0f);
    else
        display.rate = within(value, 1.0f, 60.0f);
    return true;
}

const Model* CameraBook::of(const std::string& model) const
{
    const auto there = m_models.find(small(model));
    return there == m_models.end() ? 0 : &there->second;
}

std::vector<std::string> CameraBook::modelsWith(bool displays) const
{
    std::vector<std::string> out;
    for (const auto& one : m_models)
        if (displays ? !one.second.displays.empty() : !one.second.lenses.empty())
            out.push_back(one.first);
    return out;
}

void eyeOf(const Lens& lens, const float object[16], double seconds, float out[16])
{
    float turn[3] = { lens.turn[0], lens.turn[1], lens.turn[2] };
    if (lens.sweep > 0.0f)                                              // there and back, slower where it turns round
        turn[0] += lens.sweep * static_cast<float>(std::sin(seconds / lens.every * 2.0 * 180.0 * kDegree));
    const Turn own = turned(turn);
    for (int row = 0; row < 3; ++row)
    {
        for (int i = 0; i < 3; ++i)
            out[row * 4 + i] = static_cast<float>(own.m[row][0] * object[i] + own.m[row][1] * object[4 + i] + own.m[row][2] * object[8 + i]);
        out[row * 4 + 3] = 0.0f;
    }
    for (int i = 0; i < 3; ++i)
        out[12 + i] = object[12 + i] + lens.place[0] * object[i] + lens.place[1] * object[4 + i] + lens.place[2] * object[8 + i];
    out[15] = 1.0f;
}

void cornersOf(const Display& display, const float object[16], float corners[4][3])
{
    const Turn own = turned(display.turn);
    float      right[3], up[3], middle[3];
    for (int i = 0; i < 3; ++i)
    {
        right[i] = static_cast<float>(own.m[0][0] * object[i] + own.m[0][1] * object[4 + i] + own.m[0][2] * object[8 + i]) * 0.5f * display.width;
        up[i] = static_cast<float>(own.m[1][0] * object[i] + own.m[1][1] * object[4 + i] + own.m[1][2] * object[8 + i]) * 0.5f * display.height;
        middle[i] = object[12 + i] + display.place[0] * object[i] + display.place[1] * object[4 + i] + display.place[2] * object[8 + i];
    }
    // One stands before it and looks against its front: its left is on the right hand of the screen itself.
    for (int i = 0; i < 3; ++i)
    {
        corners[0][i] = middle[i] + right[i] + up[i];
        corners[1][i] = middle[i] - right[i] + up[i];
        corners[2][i] = middle[i] + right[i] - up[i];
        corners[3][i] = middle[i] - right[i] - up[i];
    }
}

void Kept::keep(const One& one)
{
    m_all.push_back(one);
    m_all.back().model = small(one.model);
}

const Kept::One* Kept::find(const std::string& model, const float at[3]) const
{
    const std::string kind = small(model);
    const One*        best = 0;
    float             least = 1.0f;
    for (const One& one : m_all)
    {
        if (one.model != kind)
            continue;
        const float x = one.at[0] - at[0], y = one.at[1] - at[1], z = one.at[2] - at[2], away = x * x + y * y + z * z;
        if (away <= least)
        {
            least = away;
            best = &one;
        }
    }
    return best;
}

bool isBefore(const float corners[4][3], const float eye[3])
{
    float across[3], down[3], to[3];
    for (int i = 0; i < 3; ++i)
    {
        across[i] = corners[1][i] - corners[0][i];
        down[i] = corners[2][i] - corners[0][i];
        to[i] = eye[i] - 0.5f * (corners[0][i] + corners[3][i]);
    }
    return to[0] * (across[1] * down[2] - across[2] * down[1]) + to[1] * (across[2] * down[0] - across[0] * down[2]) + to[2] * (across[0] * down[1] - across[1] * down[0]) > 0.0f;
}

bool looksAt(const float corners[4][3], const float eye[3], const float ahead[3], float margin)
{
    float across[3], down[3], from[3];
    for (int i = 0; i < 3; ++i)
    {
        across[i] = corners[1][i] - corners[0][i];
        down[i] = corners[2][i] - corners[0][i];
        from[i] = eye[i] - corners[0][i];
    }
    const float normal[3] = { across[1] * down[2] - across[2] * down[1], across[2] * down[0] - across[0] * down[2], across[0] * down[1] - across[1] * down[0] };
    const float along = ahead[0] * normal[0] + ahead[1] * normal[1] + ahead[2] * normal[2];
    const float apart = from[0] * normal[0] + from[1] * normal[1] + from[2] * normal[2];
    const float wide = across[0] * across[0] + across[1] * across[1] + across[2] * across[2], high = down[0] * down[0] + down[1] * down[1] + down[2] * down[2];
    if (!(wide > 0.0f) || !(high > 0.0f) || along * apart >= 0.0f)                       // beside it, or it is behind him
        return false;
    float x = 0.0f, y = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float at = from[i] - apart / along * ahead[i];
        x += at * across[i];
        y += at * down[i];
    }
    const float beyond = margin * std::sqrt(wide / high);
    x /= wide;
    y /= high;
    return x >= -margin && x <= 1.0f + margin && y >= -beyond && y <= 1.0f + beyond;
}

int shownAt(int count, float every, double seconds)
{
    if (count <= 1 || !(every > 0.0f) || !(seconds >= 0.0))
        return 0;
    return static_cast<int>(std::fmod(std::floor(seconds / every), static_cast<double>(count)));
}

float upFrom(float across, float shape)
{
    const double half = std::tan(within(across, 1.0f, 170.0f) * 0.5 * kDegree) / (shape > 0.01f ? shape : 1.0f);
    return static_cast<float>(2.0 * std::atan(half));
}

} // namespace cameras
} // namespace hfe
} // namespace dice

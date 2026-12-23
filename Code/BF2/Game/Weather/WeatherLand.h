// [CHOSEN, not recovered] docs/weather.md. The ground of a level as the weather finds it: where it is lower than around, which is where
// water stands and fog lies, and how high it is on the whole. A sea or a lake is ground too, at the height of its water. Worked out from
// the heights of the map, a few rows at a time.
//
// Plain values, without the engine: Code/Tests/weather_land.cpp. Of a client alone, for the picture and for the ear.

#ifndef GAME_WEATHER_WEATHERLAND_H
#define GAME_WEATHER_WEATHERLAND_H

#include <vector>

namespace dice {
namespace hfe {
namespace weather {

const int kLandSide = 1024;             // places along a side of the map, however large it is

class Land
{
public:
    typedef float (*HeightAt)(void* context, float x, float z);

    Land() : m_half(0.0f), m_highest(0.0f), m_number(0), m_row(0), m_ready(false) {}

    // Another level, whose width is twice `half`: nothing is known of it yet.
    void  begin(float half);
    void  forget();
    // The next rows. True once, when all is there.
    bool  step(HeightAt heightAt, void* context, int rows);

    bool  begun() const { return m_half > 0.0f; }
    bool  ready() const { return m_ready; }
    float half() const { return m_half; }
    unsigned number() const { return m_number; }                    // another one for each level that gets ready
    // How much a place is lower than what is around it: 0 not at all, 1 by more than a man's height.
    float hollowAt(float x, float z) const { return at(0, x, z); }
    // The height of the ground around it on the whole, metres.
    float levelAt(float x, float z) const { return at(1, x, z); }
    float highest() const { return m_highest; }                     // of these; 0 before it is ready
    // kLandSide rows of kLandSide places, from the lowest z and the lowest x: the hollow, the level.
    const std::vector<float>& texels() const { return m_texels; }

private:
    float at(int which, float x, float z) const;
    void  sumRow(int row);

    float    m_half, m_highest;
    unsigned m_number;
    int      m_row;                     // the next one: kLandSide of heights, then as many of sums
    bool     m_ready;
    std::vector<float>  m_heights, m_texels;
    std::vector<double> m_near, m_far;  // of each column, over the rows around the one that is worked out
};

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERLAND_H

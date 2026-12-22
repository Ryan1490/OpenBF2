// [CHOSEN, not recovered] docs/maps.md. The minimap of a level that the game makes itself: which squares of the world are drawn
// one after the other, and the picture they become, a .dds of DXT1 with all its smaller sizes. No engine, no Direct3D.
#ifndef GAME_MINIMAPFILE_H
#define GAME_MINIMAPFILE_H

#include <atomic>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace minimap {

struct Plan
{
    float world = 0.0f;         // metres along an edge of the level, whose middle is 0/0
    int   side = 0;             // points along an edge of the picture
    int   tile = 0;             // of one square of it; 0: this window is too small
    int   across() const { return tile ? side / tile : 0; }
    int   count() const { return across() * across(); }
};

// 4096 points, 8192 from four kilometres on, 2048 for a level of half a kilometre or less. `height`: of the window.
Plan planFor(float world, int height);

// The middle of a square in the world, and its edge in metres. The first is in the north west; every second row goes back, so
// that the next one is always beside the last.
struct Square { float x, z, edge; int column, row; };
Square squareOf(const Plan& plan, int number);

// A square that was seen from a height: its ground was drawn `share` times as large as it is, a little less in a valley than on
// a hill. The same with every place where it is, so that it meets the next square. `shares`: at across x across places, from
// one edge to the other, from the north west.
std::vector<unsigned> straightened(const std::vector<unsigned>& points, int side, const std::vector<float>& shares, int across);

// 16 points, 0xRRGGBB, a row after the other.
void compress(const unsigned* points, unsigned char* block);

class File
{
public:
    explicit File(const Plan& plan);
    // tile x tile of them, from the north west. Different squares may be put there by several threads at once.
    void put(int number, const std::vector<unsigned>& points);
    // Everything was put there: the file, from its first byte to the last.
    const std::vector<unsigned char>& finish();
    // Of the points put there so far, those that have no colour at all. More than a few: something was not drawn.
    double blackShare() const;

private:
    void store(int level, int left, int top, int side, const std::vector<unsigned>& points);

    Plan m_plan;
    std::vector<unsigned char> m_bytes;
    std::vector<std::size_t>   m_levels;        // where each size begins in m_bytes
    std::vector<unsigned>      m_small;         // the whole picture where a square is 4 points wide
    std::atomic<unsigned long long> m_black, m_seen;
};

} // namespace minimap
} // namespace hfe
} // namespace dice

#endif // GAME_MINIMAPFILE_H

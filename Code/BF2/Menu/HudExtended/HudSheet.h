// [CHOSEN, not recovered] docs/hud-extended.md. One picture for the letters of many fonts, with white dots in its corner for whatever has no picture of its own: what
// comes out of one picture, one after another, goes to the card at once. No engine here: Code/Tests/hud_sheet.cpp.
#ifndef MENU_HUDEXTENDED_HUDSHEET_H
#define MENU_HUDEXTENDED_HUDSHEET_H

#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

class Sheet
{
public:
    enum { kWhite = 4 };                                        // dots, each way

    explicit Sheet(int side);
    int                  side() const { return m_side; }
    const unsigned char* dots() const { return m_dots.data(); } // blue, green, red and how much is seen, row by row
    bool                 room(int wide, int high, int& x, int& y);                                      // for one more letter; false: it is full
    void                 put(int x, int y, int wide, int high, const unsigned char* seen, int pitch);   // how much is seen of each of its dots
    bool                 news(int& x, int& y, int& wide, int& high);                                    // what has changed since it was asked last

private:
    void                       changed(int left, int top, int right, int foot);

    int                        m_side, m_x, m_y = 0, m_row;                     // where the next letter goes, and how high its row is
    int                        m_left, m_top, m_right, m_foot;
    std::vector<unsigned char> m_dots;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDSHEET_H

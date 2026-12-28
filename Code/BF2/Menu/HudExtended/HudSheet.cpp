// [CHOSEN, not recovered] See HudSheet.h.
#include "HudSheet.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

Sheet::Sheet(int side)
    : m_side(side), m_x(kWhite + 1), m_row(kWhite + 1), m_left(0), m_top(0), m_right(side), m_foot(side), m_dots(static_cast<std::size_t>(side) * side * 4, 255)
{
    for (std::size_t i = 3; i < m_dots.size(); i += 4)
        m_dots[i] = 0;
    const unsigned char all[kWhite * kWhite] = { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 };
    put(0, 0, kWhite, kWhite, all, kWhite);
}

// In rows, as high as the highest letter in each.
bool Sheet::room(int wide, int high, int& x, int& y)
{
    if (wide > m_side || high > m_side)
        return false;
    const bool next = m_x + wide > m_side;
    const int  left = next ? 0 : m_x, top = next ? m_y + m_row : m_y;
    if (top + high > m_side)
        return false;
    x = left;
    y = top;
    m_row = next ? high : std::max(m_row, high);
    m_x = left + wide;
    m_y = top;
    return true;
}

void Sheet::put(int x, int y, int wide, int high, const unsigned char* seen, int pitch)
{
    for (int row = 0; row < high; ++row)
        for (int i = 0; i < wide; ++i)
            m_dots[(static_cast<std::size_t>(y + row) * m_side + x + i) * 4 + 3] = seen[row * pitch + i];
    changed(x, y, x + wide, y + high);
}

void Sheet::changed(int left, int top, int right, int foot)
{
    m_left = std::min(m_left, left);
    m_top = std::min(m_top, top);
    m_right = std::max(m_right, right);
    m_foot = std::max(m_foot, foot);
}

bool Sheet::news(int& x, int& y, int& wide, int& high)
{
    if (m_right <= m_left || m_foot <= m_top)
        return false;
    x = m_left;
    y = m_top;
    wide = m_right - m_left;
    high = m_foot - m_top;
    m_left = m_top = m_side;
    m_right = m_foot = 0;
    return true;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

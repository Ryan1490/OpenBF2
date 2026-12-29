// Where the plants of a cell stand, Geom/GrassScatter.h: as many as in the rows of the original game, all in the cell, and in no row. No engine.
#include "../BF2/Geom/GrassScatter.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace dice::hfe::geom::grass;

namespace {
int s_failed = 0;
void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}
}

int main()
{
    const unsigned int kSide = 7;
    // How many plants stand in each hundredth of the way from one row to the next: in rows it would be a few of them.
    std::vector<int> across(20), along(20);
    int plants = 0;
    double sizes = 0.0;
    bool inside = true, squares = true;
    for (unsigned int cell = 0; cell < 400; ++cell)
        for (unsigned int kind = 0; kind < 2; ++kind)
        {
            std::vector<int> bands(kSide);
            for (unsigned int row = 0; row < kSide; ++row)
                for (unsigned int column = 0; column < kSide; ++column)
                {
                    const Place one = placeOf(cell, kind, row, column, kSide);
                    inside = inside && one.x >= 0.0f && one.x < 1.0f && one.z >= 0.0f && one.z < 1.0f && one.size >= 0.8f && one.size <= 1.2f
                          && std::fabs(one.edgeX) <= 0.5f && std::fabs(one.edgeZ) <= 0.5f;
                    ++across[static_cast<int>(std::fmod(one.x * kSide, 1.0f) * 20.0f) % 20];
                    ++along[static_cast<int>(std::fmod(one.z * kSide, 1.0f) * 20.0f) % 20];
                    ++bands[static_cast<int>(one.z * kSide)];
                    sizes += one.size;
                    ++plants;
                }
            for (const int count : bands)
                squares = squares && count == static_cast<int>(kSide);
        }
    check(inside, "all of them in their cell");
    check(squares, "as many everywhere: no bare strip and no thicket");
    check(std::fabs(sizes / plants - 1.0) < 0.01, "as high as before on the whole");
    bool rows = false;
    for (int i = 0; i < 20; ++i)
        rows = rows || std::abs(across[i] - plants / 20) > plants / 100 || std::abs(along[i] - plants / 20) > plants / 100;
    check(!rows, "no rows");
    const Place first = placeOf(1234, 1, 3, 4, kSide), again = placeOf(1234, 1, 3, 4, kSide), beside = placeOf(1235, 1, 3, 4, kSide), other = placeOf(1234, 0, 3, 4, kSide);
    check(first.x == again.x && first.z == again.z && first.size == again.size, "in the same place on every computer");
    check(first.x != beside.x && first.x != other.x, "and in another one in the next cell, and for another plant");

    std::printf(s_failed ? "%d failed\n" : "grass scatter: all right\n", s_failed);
    return s_failed != 0;
}

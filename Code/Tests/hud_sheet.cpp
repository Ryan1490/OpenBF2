// The picture that the letters of many fonts share (Menu/HudExtended/HudSheet.h): no letter lies on another one, there is nothing beside one, and only what is
// new goes to the card.
#include "../BF2/Menu/HudExtended/HudSheet.h"

#include <cstdio>
#include <string>
#include <vector>

using dice::hfe::hud::extended::Sheet;

static int s_wrong = 0;
static void check(bool is, const std::string& what)
{
    if (is)
        return;
    std::printf("WRONG: %s\n", what.c_str());
    ++s_wrong;
}

static unsigned char seenAt(const Sheet& sheet, int x, int y) { return sheet.dots()[(static_cast<size_t>(y) * sheet.side() + x) * 4 + 3]; }

int main()
{
    struct Place { int x, y, wide, high; };
    {
        Sheet sheet(64);
        check(sheet.side() == 64, "it is as large as asked for");
        bool white = true;
        for (int y = 0; y < Sheet::kWhite; ++y)
            for (int x = 0; x < Sheet::kWhite; ++x)
                white = white && seenAt(sheet, x, y) == 255;
        check(white, "its corner is white and wholly seen");
        check(seenAt(sheet, Sheet::kWhite, 0) == 0 && seenAt(sheet, 0, Sheet::kWhite) == 0, "and ends there");
        bool alike = true;
        for (size_t i = 0; i < 64u * 64u; ++i)
            alike = alike && sheet.dots()[i * 4] == 255 && sheet.dots()[i * 4 + 1] == 255 && sheet.dots()[i * 4 + 2] == 255;
        check(alike, "all of it is white: only how much is seen differs");
        int x, y, wide, high;
        check(sheet.news(x, y, wide, high) && x == 0 && y == 0 && wide == 64 && high == 64, "a new one goes to the card as a whole");
        check(!sheet.news(x, y, wide, high), "and only once");
    }
    {
        // Letters of three fonts, in turn: none of them reaches into another or into the white dots.
        Sheet              sheet(256);
        std::vector<Place> places;
        int                x, y, wide, high;
        sheet.news(x, y, wide, high);
        for (int i = 0; places.size() < 5000; ++i)
        {
            Place one = { 0, 0, 5 + i * 7 % 13, i % 3 == 0 ? 9 : i % 3 == 1 ? 14 : 23 };
            if (!sheet.room(one.wide, one.high, one.x, one.y))
                break;
            places.push_back(one);
        }
        check(places.size() > 150, "it is well filled before it is full: " + std::to_string(places.size()));
        bool inside = true, apart = true;
        for (size_t i = 0; i < places.size(); ++i)
        {
            const Place& a = places[i];
            inside = inside && a.x >= 0 && a.y >= 0 && a.x + a.wide <= 256 && a.y + a.high <= 256 && (a.x >= Sheet::kWhite + 1 || a.y >= Sheet::kWhite + 1);
            for (size_t j = 0; j < i; ++j)
            {
                const Place& b = places[j];
                apart = apart && (a.x >= b.x + b.wide || b.x >= a.x + a.wide || a.y >= b.y + b.high || b.y >= a.y + a.high);
            }
        }
        check(inside, "all of them lie in it, none on the white dots");
        check(apart, "none lies on another one");
        check(!sheet.news(x, y, wide, high), "room alone changes nothing");
    }
    {
        Sheet               sheet(128);
        int                 x, y, wide, high, atX, atY;
        const unsigned char letter[] = { 1, 2, 3, 0, 4, 5, 6, 0 };          // three dots wide in rows of four
        sheet.news(x, y, wide, high);
        check(sheet.room(3, 2, atX, atY), "there is room for one");
        sheet.put(atX, atY, 3, 2, letter, 4);
        check(seenAt(sheet, atX, atY) == 1 && seenAt(sheet, atX + 2, atY) == 3 && seenAt(sheet, atX, atY + 1) == 4 && seenAt(sheet, atX + 2, atY + 1) == 6, "it is there, dot for dot");
        check(sheet.news(x, y, wide, high) && x == atX && y == atY && wide == 3 && high == 2, "and no more than it goes to the card");
        int secondX, secondY;
        check(sheet.room(3, 2, secondX, secondY), "and for another one");
        sheet.put(atX, atY, 3, 2, letter, 4);
        sheet.put(secondX, secondY, 3, 2, letter, 4);
        check(sheet.news(x, y, wide, high) && x <= atX && x <= secondX && x + wide >= atX + 3 && x + wide >= secondX + 3 && y <= atY && y + high >= secondY + 2, "two go together");
    }
    {
        Sheet sheet(32);
        int   x, y;
        check(!sheet.room(33, 4, x, y) && !sheet.room(4, 33, x, y), "what is larger than all of it never finds room");
        check(!sheet.room(32, 30, x, y), "nor what would lie on the white dots");
        check(sheet.room(4, 4, x, y), "a small one still does");
    }
    std::printf(s_wrong ? "hud sheet: %d wrong\n" : "hud sheet: all right\n", s_wrong);
    return s_wrong ? 1 : 0;
}

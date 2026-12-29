// [CHOSEN, not recovered] docs/kits.md. What the spawn screen of the HUD leaves to our own page, which tells it before every picture
// (Menu/Modern/ModernMenuSpawning.cpp). All false, as without that page: the game goes its own way.
#ifndef MENU_OWNSPAWNPAGE_H
#define MENU_OWNSPAWNPAGE_H

#include <cstdio>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {
namespace hud {

struct OwnSpawnPage
{
    bool draws = false;                     // it stands in for the screen of the mod, which is not switched on then, not even for one picture
    bool covers = false;                    // one of our pages has the screen, and takes the key that opens the screens of the leaders
    bool hides = false;                     // the HUD is out of the picture on our account (InterfaceLight). It still goes from one mode to the next
    bool lets = false;                      // likewise, but none of our pages has the screen: who has killed him, or the view that goes into his soldier. Its keys work
    bool asks = false;                      // he says each time that he wants to come in: no place is asked for while he lives
    bool roams = false;                     // he looks around with the free camera, and wants no place either
    bool stays = false;                     // likewise, but he has only closed the page: the camera is left as it is
    void (*opens)() = 0;                    // the HUD goes to its spawn screen now: it is hidden before it is drawn once
    bool (*squads)() = 0;                   // it goes to one of its two screens of the squads. true: ours opens there instead, with the spawn screen
};

inline OwnSpawnPage& ownSpawnPage()
{
    static OwnSpawnPage s_page;
    return s_page;
}

// The HUD, and the names and flags that hang in the air. Our pages put them out, and so do the pictures that are taken of a map when it is loaded for the first time
// (docs/maps.md): both at once, then. The first one keeps how the player had them, and the last one gives that back.
class InterfaceLight
{
public:
    enum Who { Pages = 1, Pictures = 2, Player = 4 };       // Player: his key hides the HUD where it is drawn, and only while no pointer is there (HudExtended.h, hides)

    // ask: does a line of the console and returns the number in its answer
    template <class Ask> void putOut(Who who, bool out, Ask ask)
    {
        const unsigned before = m_out;
        m_out = out ? m_out | who : m_out & ~static_cast<unsigned>(who);
        ownSpawnPage().hides = (m_out & (Pages | Pictures)) != 0;
        static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
        if (s_tells && before != m_out)
            std::fprintf(stderr, "InterfaceLight: out for %u, before %u, as he had it %s\n", m_out, before, m_were[0].c_str()), std::fflush(stderr);
        static const char* const kWhat[2] = { "renderer.drawHud", "renderer.drawNametags" };
        for (int i = 0; i < 2; ++i)
        {
            const unsigned asks = i ? Pages | Pictures | Player : Pages | Pictures;
            const bool     out_ = (m_out & asks) != 0;
            if (((before & asks) != 0) == out_)
                continue;
            const std::string name = kWhat[i];
            if (out_)
                m_were[i] = ask(name);
            ask(name + " " + (out_ ? std::string("0") : m_were[i].empty() ? std::string("1") : m_were[i]));
        }
    }

private:
    unsigned    m_out = 0;
    std::string m_were[2];
};

inline InterfaceLight& interfaceLight()
{
    static InterfaceLight s_light;
    return s_light;
}

} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_OWNSPAWNPAGE_H

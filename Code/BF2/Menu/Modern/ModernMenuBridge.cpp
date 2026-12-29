// [CHOSEN, not recovered] See ModernMenuBridge.h and docs/graphics-settings.md.

#include "../HudExtended/HudExtended.h"
#include "../../Core/BuildConfig.h"
#include "../../Core/FrameClock.h"
#if !DEDICATED && defined(_WIN32)

#include "ModernMenuBridge.h"
#include "../../Game/Functions/ModLog.h"
#include "ModernMenuShake.h"
#include "ModernMenuGame.h"
#include "ModernMenuGameEngine.h"
#include "ModernMenuPlayer.h"
#include "ModernMenuShaders.h"
#include "ModernMenuSpawning.h"
#include "ModernMenuArming.h"
#include "ModernMenuFighting.h"
#include "ModernMenuOrdering.h"
#include "ModernMenuRadio.h"
#include "ModernMenuCommanding.h"
#include "ModernMenuSquads.h"
#include "../../Game/Kits/SpawnCamera.h"
#include "ModernMenuUi.h"

#include "../BF2HudManager.h"
#include "../IMenuLogic.h"
#include "../ISwiffHost.h"
#include "../../Core/ClassManager.h"
#include "../../Core/EventManager.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/MachineWatch.h"
#include "../../Game/IEventListener.h"
#include "../../Game/IModInfo.h"
#include "../../Game/MapPictures.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Sound/SoundPolicy.h"
#include "../../Game/GameClient/ViewField.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Pages/PagesEngine.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/BF2Engine.h"
#include "../../Game/Main/Game.h"
#include "../../Game/Music/MusicEngine.h"
#include "../../IO/Console/Console.h"
#include "../../IO/Input/Input.h"
#include "../../RendMisc/OverlayFrame.h"

#include <cctype>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {

extern ClassManager* classManager;
namespace io { extern IBase* inputDeviceManager; }   // Core/Globals.cpp

namespace modern {

modernmenu::UiFactory uiFactory = 0;        // ModernMenuFactory.cpp, in an image that has the pages

namespace {

// Until the game behind the page is sharp, or out of focus again; and how one picture gives way to the next: contents.con.
float seconds(const char* name) { return static_cast<float>(dice::hfe::pages::contents().number(name)); }
const char kDefaultKey[] = "Pause";         // the game and AIX use every F key, and letters are for the chat

void log(const std::string& line)
{
    std::fprintf(stderr, "ModernMenu: %s\n", line.c_str());
    std::fflush(stderr);
}

// To a small part of a millisecond: GetTickCount64 moves 64 times a second.
double seconds()
{
    LARGE_INTEGER count, second;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&second);
    return static_cast<double>(count.QuadPart) / static_cast<double>(second.QuadPart);
}

// ---- keys ----

struct NamedKey { const char* name; WPARAM key; };
const NamedKey kNamedKeys[] =
{
    { "Pause", VK_PAUSE }, { "ScrollLock", VK_SCROLL }, { "Insert", VK_INSERT }, { "Delete", VK_DELETE },
    { "Home", VK_HOME }, { "End", VK_END }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT }, { "Tab", VK_TAB },
    { "NumpadMultiply", VK_MULTIPLY }, { "NumpadAdd", VK_ADD }, { "NumpadSubtract", VK_SUBTRACT },
    { "NumpadDecimal", VK_DECIMAL }, { "NumpadDivide", VK_DIVIDE }
};

// The name in the player's file. Empty for a key that cannot open the page.
std::string keyName(WPARAM key)
{
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
        return std::string(1, static_cast<char>(key));
    if (key >= VK_F1 && key <= VK_F24)
        return "F" + std::to_string(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
        return "Numpad" + std::to_string(key - VK_NUMPAD0);
    for (std::size_t i = 0; i < sizeof(kNamedKeys) / sizeof(kNamedKeys[0]); ++i)
        if (kNamedKeys[i].key == key)
            return kNamedKeys[i].name;
    return std::string();
}

WPARAM keyNamed(const std::string& name)
{
    for (WPARAM key = 1; key < 255; ++key)
        if (graphics::sameValue(keyName(key), name))
            return key;
    return VK_PAUSE;
}

} // namespace

// As the keyboard of this machine calls it, in UTF-8.
std::string keyLabel(WPARAM key)
{
    LONG code = static_cast<LONG>(MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC)) << 16;
    switch (key)
    {
    case VK_PAUSE: code = 0x45 << 16; break;        // what Windows answers for it is NumLock's
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT: case VK_DIVIDE:
        code |= 1 << 24; break;
    default: break;
    }
    wchar_t wide[64] = L"";
    char text[192] = "";
    if (GetKeyNameTextW(code, wide, 64) <= 0
        || WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, sizeof(text), 0, 0) <= 0)
        return keyName(key);
    return text;
}

namespace {

// ---- state ----

// A mod with pages of its own has an arrangement of its own: its blocks stand elsewhere. Asked for once: a line of the console makes no other mod.
std::string layoutFile()
{
    IBase* const info = dice::hfe::pages::book().lines().empty() ? 0 : classManager->getSingleton(std::string("ModInfo"));
    const IModInfo::Mod* const mod = info ? static_cast<IModInfo*>(info)->getCurrentMod() : 0;
    return mod && !mod->name.empty() ? "OpenBF2Pages." + mod->name + ".con" : std::string("OpenBF2Pages.con");
}

class Overlay final : public IEventListener, public modernmenu::Backend
{
public:
    bool  started = false;
    bool  shown = false;                    // the options; the button of the main menu comes and goes with that menu
    bool  paused = false;                   // the pause page over a running game
    bool  waited = false;                   // the loading page over it
    bool  spawns = false;                   // the page of the spawn screen over it
    // A page was the last thing drawn. The menu below it can be gone already: that of a load is, before the first picture of the game says
    // whether the page waits for the player.
    bool  onPage() const { return m_drawn >= 0; }

    void handleEvent(EventCategory category, unsigned int id, EventNode*, void* data) override
    {
        if (category == ECHud)
        {
            if (id >= 46 && id <= 50 && data)
                squading::calls(static_cast<int>(id), *static_cast<const unsigned short*>(data));
            return;
        }
        if (id == kBackdropEvent && data)
            *static_cast<Backdrop*>(data) = arming::open() && spawning::shown() ? arming::backdropNow() : commanding::feedNow();
        if (id != kOverlayFrameEvent || !data)
            return;
        const OverlayFrame& frame = *static_cast<const OverlayFrame*>(data);
        if (frame.open)
            draw(frame);
    }

    // The main menu, with or without a level behind it, but not its loading screen.
    bool inMainMenu() const
    {
        return menuLogic && menuLogic->getClassId() == CID_MainMenuLogic && (!game || m_worldSeen)
            && !graphics::levelLoading() && graphics::profileChosen();
    }

    bool works() const { return started && !m_failed && graphics::active(); }
    // docs/modern-menu.md: this menu in place of the original one.
    bool replacesMenu() const
    {
        return works() && dice::hfe::functions::on(dice::hfe::functions::PagesMenu) && graphics::value(graphics::settingNamed("page.menu")) != "original";
    }
    // docs/kits.md: and the page of the spawn, with those beside it; a mod can have it and keep a menu of its own.
    bool replacesSpawn() const
    {
        return works() && dice::hfe::functions::on(dice::hfe::functions::PagesSpawn) && graphics::value(graphics::settingNamed("page.spawn")) == "modern";
    }

    bool onOwnPage() const { return !shown && m_page >= static_cast<int>(modernmenu::Page::Home); }
    bool comesIn() const { return m_page == static_cast<int>(modernmenu::Page::Spawn) || m_page == static_cast<int>(modernmenu::Page::Squad)
                                        || m_page == static_cast<int>(modernmenu::Page::Arsenal) || m_page == static_cast<int>(modernmenu::Page::Command); }
    bool fades() const { return m_fade > 0.0f; }
    bool leavesConsole() const { return spawns && !shown && !paused && !waited && !(m_ui && m_ui->writes()); }

    // The page that has the screen in this frame, or -1.
    int pageOf(const OverlayFrame& frame)
    {
        using modernmenu::Page;
        if (modern::pageLeaves())
            return static_cast<int>(Page::Leaving);         // from the pause page on, over the game and the menu that opens for it
        if (modern::levelChanges())
            return static_cast<int>(Page::Loading);
        if (shown)
            return static_cast<int>(Page::Settings);
        if (frame.world && modern::pageWaits())
            return static_cast<int>(Page::Loading);         // it covers the game while the pictures are taken, and until he enters
        if (frame.world && (paused || spawns))
            return static_cast<int>(paused ? Page::Pause : squading::open() ? Page::Squad : arming::open() ? Page::Arsenal : commanding::open() ? Page::Command : Page::Spawn);
        if (frame.world)
            return -1;
        if (menuLogic && replacesMenu())
        {
            if (menuLogic->getClassId() == CID_BetweenRoundsLogic)
            {
                modern::begun();
                return static_cast<int>(roundIsOver() ? Page::Round : Page::Loading);
            }
            if (menuLogic->getClassId() == CID_MainMenuLogic)
                return static_cast<int>(modern::sheetsWanted() ? Page::Sheet : modern::pageBegins() ? Page::Loading : Page::Home);
        }
        return inMainMenu() && dice::hfe::functions::on(dice::hfe::functions::PagesOptions) ? static_cast<int>(Page::Corner) : -1;
    }

    // docs/mod-functions.md: without a line of the mod there is neither the button nor the key of our options.
    static bool hasOptions()
    {
        return dice::hfe::functions::on(dice::hfe::functions::PagesOptions) || dice::hfe::functions::on(dice::hfe::functions::PagesMenu);
    }

    // One menu serves the loading of a level and the end of a round. A load raises its flag before the menu opens; the end of
    // a round has the names of the teams instead.
    bool roundIsOver()
    {
        ui::ISwiffHost* const host = menuLogic->getSwiffHost();
        if (m_rounds != menuLogic)
        {
            const SwiffEndOfRoundInfo* const info = host ? host->getEndOfRoundInfo() : 0;
            m_roundOver = info && !host->getFlag7B8() && !info->teams[0].name.empty();
            m_rounds = menuLogic;
        }
        if (host && host->getFlag7B8())
            m_roundOver = false;
        return m_roundOver;
    }

    // The page of a load has the screen, not the one of a finished round.
    bool loadsLevel() const
    {
        if (!menuLogic || menuLogic->getClassId() != CID_BetweenRoundsLogic || !replacesMenu())
            return false;
        ui::ISwiffHost* const host = menuLogic->getSwiffHost();
        return host && (host->getFlag7B8() || (m_rounds == menuLogic && !m_roundOver));
    }

    void draw(const OverlayFrame& frame)
    {
        m_inWorld = frame.world;
        if (!menuLogic)
            m_rounds = 0;
        if (frame.world)
            m_worldSeen = true;
        else if (!game || graphics::levelLoading())
            m_worldSeen = m_fieldHidden = false;
        if (shown && !frame.world && !inMainMenu())
            close();                                // a level is being loaded, or the round is over
        if (paused && !frame.world)
            paused = false;                         // the game ended below it
        m_cornerShown = false;
        if (!m_keysOffered && !shown && graphics::active() && graphics::profileChosen() && hasOptions())
        {
            m_keysOffered = true;
            static const int kNear = graphics::settingNamed("keys.near");
            if (graphics::value(kNear).empty())
            {
                player::offerKeys();
                graphics::choose(kNear, "1");
                graphics::writeNow();
            }
        }
        const bool spawned = spawns;
        spawns = spawning::frame(frame.world && !menuLogic && replacesSpawn(), m_scoresKey != 0);
        if (spawns && !spawned)
        {
            m_cameAt = GetTickCount64();
            if (m_ui)
                m_ui->comesBack();
        }
        std::string army;
        const bool comes = spawns && spawning::waits(army);
        music::frame(modern::pageLeaves(), comes, army, comes ? modern::levelNamed() : std::string());     // docs/music.md
        const int page = pageOf(frame);
        player::walks(comesIn() && m_ui && !m_ui->writes() && !m_ui->arranging());
        const POINT pointed = m_pointed;
        GetCursorPos(&m_pointed);
        commanding::frame(page == static_cast<int>(modernmenu::Page::Command),
                          page == static_cast<int>(modernmenu::Page::Command) || page == static_cast<int>(modernmenu::Page::Squad) || page == static_cast<int>(modernmenu::Page::Spawn),
                          pointed.x != m_pointed.x || pointed.y != m_pointed.y);     // before what comes back early: his picture from above goes with his page
        if (frame.world && mappictures::taking())
            mappictures::take(frame.save, frame.read, frame.height);
        const bool waits = frame.world && modern::pageWaits();
        if (waited && !frame.world)
            modern::stopWaiting();                  // the game ended below it
        if ((waited && !waits) || (spawned && !spawns && !paused && !shown))
            giveBack();
        if (spawned && !spawns)                     // the next time it opens where he comes in
        {
            squading::turnTo(0);
            arming::turnTo(0);
            commanding::turnTo(0);
            arming::frame(false);
        }
        waited = waits;

        using modernmenu::Page;
        const int before = m_drawn;
        const bool loading = page == static_cast<int>(Page::Loading);
        const bool moves = frame.keep && frame.fade && graphics::value(graphics::settingNamed("style.still")) != "1";
        m_drawn = page == static_cast<int>(Page::Corner) || page == static_cast<int>(Page::Sheet) ? -1 : page;
        m_page = -1;
        // Another page, or the game, takes the place of a page: that one once more, and this picture fades out over what comes.
        // A load that is on its way already gets its page at once: its next picture may be long in coming.
        if (moves && m_ui && before >= 0 && page != before && (!loading || frame.world || modern::pageBegins() || modern::levelChanges()))
        {
            ground(frame, before);
            const bool again = m_ui->drawAgain(frame.device, frame.width, frame.height);
            fade(frame, false);
            if (again)
            {
                keep(frame, seconds(page >= 0 ? "page.turnSeconds" : before == static_cast<int>(Page::Loading) ? "page.enterSeconds" : "page.closeSeconds"), true);
                if (before == static_cast<int>(Page::Loading) && frame.world)
                {
                    m_settleFrom = m_settleLast = seconds();
                    m_settleBest = 1.0;
                    m_settled = 0;
                }
                return;
            }
        }
        if (page < 0)
        {
            field(frame);
            fade(frame, false);
            if (spawncamera::leaps())               // to the one who has killed him, or back: docs/combat.md
            {
                if (moves && m_ui)
                    keep(frame, seconds("page.tabSeconds"), false);
                spawncamera::leap();
            }
            return;
        }
        if (!ui(frame.device))
        {
            closePause();
            return;
        }
        if (shown || paused || waits || spawns)
        {
            releaseMouse(!shown && !paused);
            pointer(true);
        }
        if (shown)
            player::frame();
        if (moves && before < 0 && m_drawn >= 0 && (frame.world || overFilm(frame, page)))
        {
            if (overFilm(frame, page) && frame.film)
                frame.film();
            fade(frame, false);
            keep(frame, seconds("page.openSeconds"), false);       // what the player sees now, without the page
        }
        ground(frame, page);
        frame.covers = page != static_cast<int>(Page::Corner);
        m_width = frame.width;
        m_height = frame.height;
        if (!m_ui->draw(static_cast<modernmenu::Page>(page), frame.device, frame.width, frame.height))
        {
            close();                                // the keyboard must not stay with a page nobody sees
            closePause();
            modern::stopWaiting();
            spawning::stop();                       // the spawn screen of the mod
            modern::beginNow();                     // a match that waited for it
            modern::leaveNow();                     // or the way out
            m_failed = m_failed || page >= static_cast<int>(modernmenu::Page::Home);     // the original menu then
            return;
        }
        fade(frame, loading);
        // [CHOSEN, not recovered] docs/kits.md: the game behind the page of the spawn is about to be seen from another place.
        if (moves && (m_ui->turned() || spawncamera::leaps()))
            keep(frame, seconds("page.tabSeconds"), false);
        if (spawncamera::leaps())
            spawncamera::leap();
        if (loading && m_fade <= 0.0f)
            modern::beginNow();                     // the match that waits for this page to be there
        if (page == static_cast<int>(Page::Leaving) && m_fade <= 0.0f)
            modern::leaveNow();
        if (page == static_cast<int>(modernmenu::Page::Sheet) && m_fade <= 0.0f)      // or the page before is still in the picture
            modern::sheetDrawn(frame.save, frame.width);
        if (m_arrange && page != static_cast<int>(modernmenu::Page::Settings) && (m_arrangeOn < 0 || page == m_arrangeOn))
        {
            m_arrange = false;
            m_ui->arrange();
        }
        if (m_arrange && GetTickCount64() - m_arrangeAt > 4000)
            m_arrange = false;                      // that page does not come: he is commander, or the round is over
        if (page != m_page)
            m_laid = false;
        m_page = page;
        m_cornerShown = page == static_cast<int>(modernmenu::Page::Corner);
    }

    // His squad, over the match that he plays: docs/squads.md.
    void field(const OverlayFrame& frame)
    {
        if (!frame.world || menuLogic || m_failed || m_fieldFailed || !graphics::active() || !hudManager)
            return;
        if (squading::lies())
            hudManager->clearDeathMessage();        // ours says it, and how long he still has
        else if (!squading::roams() && !fighting::covers() && !ordering::open() && (m_fieldHidden || (!fighting::shows() && !radio::offered() && (!squading::plays() || !dice::hfe::functions::on(dice::hfe::functions::HudSquadList)))))
            return;
        modernmenu::Ui* const pages = ui(frame.device);
        m_fieldFailed = !pages || !pages->field(frame.device, frame.width, frame.height);
    }

    // ---- movement ----

    bool overFilm(const OverlayFrame& frame, int page) const
    {
        return !frame.world && static_cast<int>(modernmenu::Page::Pause) >= page && replacesMenu();
    }

    // What is behind a page: the film of the main menu, or the game out of focus. Loading and the end of a round cover all.
    void ground(const OverlayFrame& frame, int page)
    {
        using modernmenu::Page;
        if (overFilm(frame, page) && frame.film)
            frame.film();
        if (page == static_cast<int>(Page::Settings) || (frame.world && page == static_cast<int>(Page::Pause)))
            soften(frame, page == static_cast<int>(Page::Settings));
    }

    // Everything so far is the picture that is going to fade. `whole`: it is a page that leaves, as the style has it.
    void keep(const OverlayFrame& frame, float seconds, bool whole)
    {
        const modernmenu::Change change = m_ui->change();
        m_fadeSeconds = (std::max)(0.01f, seconds * change.time);
        m_way = whole && change.way == "slide" ? 's' : whole && change.way == "zoom" ? 'z' : 'f';
        m_fade = change.way != "none" && change.time > 0.0f && frame.keep() ? 1.0f : 0.0f;
        m_fadedAt = 0.0;                            // it begins after the next picture, however long that takes
    }

    // The first pictures of a level are long in coming: all of it is drawn for the first time, and everybody comes in at once. The page of the load stays
    // until they follow each other evenly, three seconds at most; what comes then fades in without a jerk.
    bool settles()
    {
        if (m_settleFrom <= 0.0)
            return false;
        const double now = seconds(), took = now - m_settleLast;
        m_settleLast = now;
        m_settleBest = (std::min)(m_settleBest, (std::max)(0.001, took));
        m_settled = took < (std::max)(0.030, 1.8 * m_settleBest) ? m_settled + 1 : 0;
        if (m_settled < 12 && now - m_settleFrom < 3.0)
            return true;
        char text[80];
        std::snprintf(text, sizeof text, "the page of the load has stayed for %.0f ms", 1000.0 * (now - m_settleFrom));
        frameclock::mark(text);
        m_settleFrom = 0.0;
        return false;
    }

    // One that was long in coming does not make it jump. A load has few pictures: it takes longer steps then.
    void fade(const OverlayFrame& frame, bool loading)
    {
        if (m_fade <= 0.0f)
        {
            m_settleFrom = 0.0;
            return;
        }
        if (settles())
        {
            frame.fade(1.0f, 0.0f, 0.0f);
            return;
        }
        const double now = seconds();
        if (m_fadedAt > 0.0)
            m_fade -= static_cast<float>((std::min)(now - m_fadedAt, loading ? 0.1 : 0.04)) / m_fadeSeconds;
        m_fadedAt = now;
        const float left = m_fade * m_fade * m_fade;        // quickly at first: two texts are not read one over the other
        if (m_fade > 0.0f && m_way == 's')
            frame.fade(1.0f, left - 1.0f, 0.0f);    // it goes to the left, and what comes was below it
        else if (m_fade > 0.0f)
            frame.fade(left, 0.0f, m_way == 'z' ? 0.14f * (1.0f - left) : 0.0f);
    }

    // docs/modern-menu.md, "As many pictures as the screen has". Retail allows 100 a second until the scripts of a level say otherwise. On a
    // screen that has more, or fewer, a map that is pulled then goes in uneven steps.
    double pace(double wanted)
    {
        const bool menu = menuLogic && menuLogic->getClassId() == CID_MainMenuLogic && (shown || m_page == static_cast<int>(modernmenu::Page::Home));
        if (!menu || !m_window || IsIconic(m_window))
            return m_inWorld && m_window ? (std::max)(wanted, limited()) : wanted;
        if (!graphics::ownsScreen() && m_slowWaits < 3)
        {
            // Windows puts every window together once for each picture of the screen, and tells when.
            typedef HRESULT (WINAPI* Flush)();
            static const Flush s_flush = reinterpret_cast<Flush>(GetProcAddress(LoadLibraryA("dwmapi.dll"), "DwmFlush"));
            const double before = seconds();
            if (s_flush && SUCCEEDED(s_flush()))
            {
                m_slowWaits = seconds() - before > 0.1 ? m_slowWaits + 1 : 0;       // a screen that sleeps is not waited for
                return 0.0;
            }
        }
        const int rate = screenRate();
        return rate > 1 ? 1.0 / rate : wanted;              // 0 and 1: "that of the screen", which says nothing
    }

    // How long a picture of a match has to last at least, for the player wants no more of them: docs/graphics-settings.md, "Pictures a second".
    double limited()
    {
        if (GetTickCount64() >= m_limitAt)
        {
            m_limitAt = GetTickCount64() + 250;
            const std::string chosen = graphics::value(graphics::settingNamed("screen.frameLimit"));
            m_limit = chosen == "screen" ? screenRate() : std::atoi(chosen.c_str());
        }
        return m_limit > 1 ? 1.0 / m_limit : 0.0;
    }

    int screenRate()
    {
        if (GetTickCount64() >= m_rateAt)
        {
            m_rateAt = GetTickCount64() + 2000;
            MONITORINFOEXA monitor = {};
            monitor.cbSize = sizeof(monitor);
            DEVMODEA mode = {};
            mode.dmSize = sizeof(mode);
            m_rate = GetMonitorInfoA(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST), &monitor)
                     && EnumDisplaySettingsA(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) ? static_cast<int>(mode.dmDisplayFrequency) : 0;
        }
        return m_rate;
    }

    // The menu key in a running game. False when the original menu is to answer it.
    bool openPause()
    {
        if (paused || !replacesMenu() || menuLogic)
            return paused;
        paused = true;
        m_pausedAt = GetTickCount64();
        m_softness = 1.0f;                      // the page fades in as a whole
        m_sharpUntil = 0;
        m_softenedAt = seconds();
        releaseMouse();
        return true;
    }

    void closePause()
    {
        if (!paused)
            return;
        paused = false;
        if (!shown && !spawns)
            giveBack();
    }

    // The mouse, to the game.
    void giveBack()
    {
        pointer(false);
        if (m_mouseReleased && !menuLogic)
            static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)->getInputDevice(io::IDFMouse)->activate();
        m_mouseReleased = false;
    }

    // The game behind the page is out of focus, except for a moment after a graphics setting was changed: that is what
    // the player wants to see then.
    void soften(const OverlayFrame& frame, bool withSheet)
    {
        const double now = seconds();
        const float step = static_cast<float>((std::min)(0.04, now - m_softenedAt)) / seconds("page.softSeconds");
        m_softenedAt = now;
        const bool sharp = frame.world && GetTickCount64() < m_sharpUntil;
        m_softness = sharp ? (std::max)(0.0f, m_softness - step) : (std::min)(1.0f, m_softness + step);
        float sheet[4];                             // below the letters it stays as it is
        const bool there = m_ui && withSheet && m_ui->sheet(sheet);
        const std::string blur = graphics::value(graphics::settingNamed("style.blur"));
        const float most = blur == "none" ? 0.0f : blur == "light" ? 0.5f : 1.0f;
        if (frame.soften && most > 0.0f && (there || m_softness > 0.0f))
            frame.soften(m_softness * most, there ? sheet : 0);
    }

    void stop()
    {
        close();
        paused = false;
        delete m_ui;
        m_ui = 0;
    }

    // ---- input ----

    void readLoadingInput()
    {
        if (!started || m_page != static_cast<int>(modernmenu::Page::Loading))
            return;
        static const UINT kRanges[][2] = { { WM_MOUSEFIRST, WM_MOUSELAST }, { WM_KEYDOWN, WM_KEYUP } };
        static const bool s_traced = std::getenv("OPENBF2_MENU_TRACE") != nullptr;
        MSG one;
        for (const auto& range : kRanges)
            while (PeekMessageA(&one, 0, range[0], range[1], PM_REMOVE | PM_NOYIELD))
            {
                if (range[0] == WM_MOUSEFIRST)
                    m_usedAt = GetTickCount64();
                if (s_traced && one.message != WM_MOUSEMOVE)
                    std::fprintf(stderr, "ModernMenu: message %x was read during the loading, %u ms after it was sent\n", one.message, GetTickCount() - one.time);
                message(one.hwnd, one.message, one.wParam, one.lParam);
            }
    }

    bool loadingInUse() const { return GetTickCount64() - m_usedAt < 400; }

    bool message(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        m_window = window;
        if ((message == WM_KEYDOWN || message == WM_CHAR) && wParam != VK_ESCAPE && leavesConsole() && io::mainConsole && io::mainConsole->getConsoleActive())
            return false;                           // it is written into the console
        switch (message)
        {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            return keyDown(wParam, (lParam & (1 << 30)) != 0);
        case WM_CHAR:
            if (radio::writes() && !shown && !onOwnPage())
            {
                wchar_t wide = static_cast<wchar_t>(wParam);
                const char narrow = static_cast<char>(wParam);
                if (IsWindowUnicode(window) || MultiByteToWideChar(CP_ACP, 0, &narrow, 1, &wide, 1) == 1)
                    radio::character(wide);
                return true;
            }
            if (onOwnPage() && m_ui)
            {
                wchar_t wide = static_cast<wchar_t>(wParam);
                const char narrow = static_cast<char>(wParam);
                if (IsWindowUnicode(window) || MultiByteToWideChar(CP_ACP, 0, &narrow, 1, &wide, 1) == 1)
                    m_ui->character(wide);
                return true;
            }
            return shown || held();
        case WM_SYSCHAR:
            return shown || held();
        case WM_MOUSEMOVE:
            if (shown || m_cornerShown || onOwnPage())
                movePointer(window, static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            return shown || onOwnPage();
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_LBUTTONUP:
            if (shown && player::capturing())
                return true;
            if (!shown && !onOwnPage() && !(m_cornerShown && m_ui && m_ui->pointerOnPage()))
                return false;
            if (m_ui)
                m_ui->mouseButton(message != WM_LBUTTONUP);
            return true;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_RBUTTONUP:
            if (!onOwnPage() || !m_ui)
                return false;
            m_ui->mouseButton(message != WM_RBUTTONUP, 1);
            return true;
        case WM_MOUSEWHEEL:
            if ((shown || onOwnPage()) && m_ui && !player::capturing())
                m_ui->mouseWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA, (GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL) != 0);
            return shown || onOwnPage();
        case WM_KEYUP:
            if (wParam == m_scoresKey)
                m_scoresKey = 0;
            if (m_inWorld && !keyName(wParam).empty())          // one without a name is none of the HUD's; empty would mean all of them
                hud::extended::released(keyName(wParam));
            return false;
        case WM_ACTIVATEAPP:
            if (!wParam)
            {
                m_waitsForKey.clear();
                m_scoresKey = 0;
                hud::extended::released(std::string());
            }
            return false;
        default:
            return false;
        }
    }

    bool held()
    {
        if (!m_heldKey)
            return false;
        if (GetAsyncKeyState(static_cast<int>(m_heldKey)) & 0x8000)
        {
            m_heldUntil = GetTickCount64() + 100;   // the game reads the keyboard at its own rate
            return true;
        }
        if (GetTickCount64() < m_heldUntil)
            return true;
        m_heldKey = 0;
        return false;
    }

    // ---- what the page asks ----

    void log(const std::string& line) override { modern::log(line); }
    void wrong(const std::string& line) override { dice::hfe::modlog::wrong("ModernMenu: %s", line.c_str()); }

    std::string language() override
    {
        std::string wanted = graphics::value(graphics::settingNamed("page.language"));
        if (wanted == "game")
            wanted = hfe::settings->stringGet("GSLanguage", "English");
        for (std::size_t i = 0; i < wanted.size(); ++i)
            wanted[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(wanted[i])));
        return wanted.find_first_not_of("abcdefghijklmnopqrstuvwxyz") == std::string::npos ? wanted : "english";
    }

    std::vector<modernmenu::SettingRow> settings(const std::string& tab) override
    {
        std::vector<modernmenu::SettingRow> rows;
        if (tab == "sound")
            rows = player::sound();
        if (tab == "game" || tab == "hud")
            rows = player::play(tab == "hud");
        if (tab == "controls")
            rows = player::controls();
        rows.erase(std::remove_if(rows.begin(), rows.end(), [&tab](const modernmenu::SettingRow& one) { return !onTab(tab, one.group, one.name); }), rows.end());
        for (int i = 0; i < graphics::settingCount(); ++i)
        {
            const graphics::Setting& one = graphics::setting(i);
            const std::string group = one.group;
            // [CHOSEN, not recovered] #15. Saved values stay in the profile.
            if (group == "volume" && !soundpolicy::session().active &&
                (!std::strcmp(one.name, "sound.spotted") || !std::strcmp(one.name, "sound.spottedRepeat")))
                continue;
            if (!onTab(tab, group, one.name) || !player::offers(group) || !graphics::available(i))
                continue;
            modernmenu::SettingRow row;
            row.name = one.name;
            row.group = group;
            row.value = graphics::value(i);
            const std::vector<std::string> places = placesOf(i);
            row.places = static_cast<int>(places.size());
            row.place = nearest(places, row.value);
            row.fraction = row.places > 1 ? static_cast<float>(row.place) / (row.places - 1) : 0.0f;
            row.kind = group == "colours" && places.empty() ? modernmenu::Kind::Colour : places.empty() ? modernmenu::Kind::Button
                     : isSwitch(one.name, places) ? modernmenu::Kind::Switch
                     : dice::hfe::pages::contents().lists("options.rails", one.name) ? modernmenu::Kind::Slider : modernmenu::Kind::Choice;
            if (row.kind == modernmenu::Kind::Choice && places.size() <= 3)
                row.all = places;
            row.when = one.when == graphics::AtOnce ? modernmenu::AtOnce
                     : one.when == graphics::NextLevel ? modernmenu::NextLevel : one.when == graphics::AtStart ? modernmenu::NextStart : modernmenu::AtMenu;
            row.cpu = one.cpu;
            row.gpu = one.gpu;
            row.memory = one.memory;
            row.waits = graphics::waits(i);
            row.lightened = graphics::lightenedNow(i);
            if (row.name == "screen.renderer" && graphics::rendererNow() == graphics::RendererFellBack)
            {
                row.why = "screen.renderer.fellBack";
                row.whyAbout = "screen.renderer=" + graphics::rendererInUse();
            }
            if (row.name.compare(0, 8, "arrange.") == 0 && !m_inWorld)
            {
                row.off = true;
                row.why = "arrange.inMatch";
            }
            if (readsDepth(row.name) && graphics::rendererInUse() == "d3d9")
            {
                row.off = true;
                row.value = "0";                    // whatever was chosen with the other renderer: it does nothing here
                row.why = "screen.renderer.needed";
            }
            if (ofLamps(row.name) && !row.off && (graphics::rendererInUse() != "dx12" || !modHasLamps(row.name)))
            {
                row.off = true;
                row.value = "0";
                row.why = graphics::rendererInUse() != "dx12" ? "screen.renderer.needed" : "light.lamps.ofMod";
            }
            // below the others of its heading
            auto after = rows.end();
            while (after != rows.begin() && (after - 1)->group != group)
                --after;
            rows.insert(after == rows.begin() ? rows.end() : after, row);
        }
        if (tab == "game" && dice::hfe::pages::contents().lists("options.game", "shaking"))
            shaking::add(rows);
        if (dice::hfe::pages::contents().lists("options." + tab, "renderer"))
            shaders::add(rows, m_inWorld);
        const std::vector<std::string>& headings = dice::hfe::pages::contents().list("options." + tab);
        const auto place = [&headings](const modernmenu::SettingRow& one) { return std::find(headings.begin(), headings.end(), one.group) - headings.begin(); };
        std::stable_sort(rows.begin(), rows.end(), [&place](const modernmenu::SettingRow& a, const modernmenu::SettingRow& b) { return place(a) < place(b); });
        return rows;
    }

    // Drawn from the depth of the picture, which the game's own Direct3D 9 does not hand out.
    static bool readsDepth(const std::string& name) { return name == "shadows.contact" || name == "light.sunRays"; }

    // Worked out by the graphics card with Direct3D 12 alone, and only where the mod has it: docs/lamps.md.
    static bool ofLamps(const std::string& name) { return name == "light.lamps" || name == "light.bounce"; }
    static bool modHasLamps(const std::string& name)
    {
        return dice::hfe::functions::on(name == "light.lamps" ? dice::hfe::functions::LampsMany : dice::hfe::functions::LampsBounce);
    }

    // Whether that tab has the heading, and the mod does not hide the setting: contents.con.
    static bool onTab(const std::string& tab, const std::string& group, const std::string& name)
    {
        return dice::hfe::pages::contents().lists("options." + tab, group) && !dice::hfe::pages::contents().lists("options.hidden", name);
    }

    // The values of a setting as the page shows them, off before on. A list starts with its default, which may be on.
    static std::vector<std::string> placesOf(int index)
    {
        std::vector<std::string> places = graphics::offered(index);
        if (places.size() == 2 && places[0] == "1" && places[1] == "0")
            places[0].swap(places[1]);
        return places;
    }

    static bool isSwitch(const std::string& name, const std::vector<std::string>& places)
    {
        return places.size() == 2 && places[0] == "0" && places[1] == "1" && !dice::hfe::pages::contents().lists("options.named", name);
    }

    void slide(const std::string& name, float fraction, bool done) override
    {
        const int index = graphics::settingNamed(name);
        bool      shows = false;
        if (index < 0 && shaking::slide(name, fraction, done, shows))
            return shows ? showGame() : void();
        if (index < 0)
            return player::slide(name, fraction, done);
        const std::vector<std::string> places = placesOf(index);
        const int last = static_cast<int>(places.size()) - 1;
        const int place = (std::min)(last, (std::max)(0, static_cast<int>(fraction * last + 0.5f)));
        showGame(index);
        if (last > 0 && place != nearest(places, graphics::value(index)))
            graphics::choose(index, places[place]);
    }

    std::vector<std::string> maps() override { return player::maps(); }
    std::string map() override { return player::map(); }
    void chooseMap(const std::string& name) override { player::chooseMap(name); }
    std::vector<modernmenu::BindingRow> bindings() override { return player::bindings(); }
    void bind(const std::string& name, bool second) override { player::bind(name, second); }
    void clear(const std::string& name, bool second) override { player::clear(name, second); }
    std::string notice(std::string& about) override
    {
        const std::string keys = player::notice(about);
        if (!keys.empty())
            return keys;
        const std::string made = shaders::notice(about);
        const std::string set = made.empty() ? shaking::notice(about) : made;
        return set;
    }
    bool canExchange() override { return player::canExchange(); }
    void exchange() override { player::exchange(); }

    const dice::hfe::pages::Book* book(unsigned& said, bool& outlined) override
    {
        const dice::hfe::pages::Book& book = dice::hfe::pages::book();
        said = dice::hfe::pages::said();
        outlined = dice::hfe::pages::outlined();
        return &book;
    }

    void readAgain() override { dice::hfe::pages::changed(); }

    // Beside his settings; read again with each page, since another profile may have been chosen.
    const dice::hfe::pages::Layout* layout() override
    {
        if (!dice::hfe::functions::on(dice::hfe::functions::PagesArrange) || !graphics::profileChosen())
            return nullptr;
        if (m_layoutFile.empty())
            m_layoutFile = layoutFile();
        std::string text;
        if (!m_laid && !graphics::profileText(m_layoutFile, text))
            text.clear();
        if (!m_laid && text != m_layoutText)
        {
            m_layoutText = text;
            m_layout.read(text);
        }
        m_laid = true;
        return &m_layout;
    }
    void keep(const dice::hfe::pages::Layout& layout) override
    {
        m_layout = layout;
        m_layoutText = layout.text();
        graphics::keepProfileText(m_layoutFile, m_layoutText);
    }
    std::string exported(const std::string& page, const std::string& lines) override
    {
        const std::string file = "OpenBF2Pages_" + page + ".con";
        graphics::keepProfileText(file, lines);
        return file;
    }
    void arrange(const std::string& page) override
    {
        close();
        m_arrange = true;
        m_arrangeOn = page == "spawn" ? static_cast<int>(modernmenu::Page::Spawn) : page == "squad" ? static_cast<int>(modernmenu::Page::Squad)
                    : page == "arsenal" ? static_cast<int>(modernmenu::Page::Arsenal) : page == "command" ? static_cast<int>(modernmenu::Page::Command) : -1;
        m_arrangeAt = GetTickCount64();
        if (m_arrangeOn < 0)
            return;
        closePause();
        squading::turnTo(m_arrangeOn == static_cast<int>(modernmenu::Page::Squad) ? 1 : 0);
        arming::turnTo(m_arrangeOn == static_cast<int>(modernmenu::Page::Arsenal) ? 2 : 0);
        commanding::turnTo(m_arrangeOn == static_cast<int>(modernmenu::Page::Command) ? 3 : 0);
        spawning::open();
    }

    modernmenu::Look look() override
    {
        const auto chosen = [](const char* name) { return graphics::value(graphics::settingNamed(name)); };
        modernmenu::Look look;
        look.style = chosen("style.name");
        look.palette = chosen("colour.palette");
        for (const char* role : { "panel", "text", "accent", "side1", "side2", "warn" })       // the panel first: others follow from it
        {
            const std::string own = chosen((std::string("colour.") + role).c_str());
            if (!own.empty())
                look.colours.emplace_back(role, own);
        }
        look.change = chosen("style.change") == "style" ? std::string() : chosen("style.change");
        const std::string width = chosen("style.width");
        look.wide = width == "wide" || (width == "game" && !m_inWorld);
        const std::string panel = chosen("style.panel"), text = chosen("style.text");
        look.panel = panel == "clear" ? 0.62f : panel == "solid" ? 1.0f : 0.87f;
        look.text = text == "small" ? 0.88f : text == "large" ? 1.12f : text == "larger" ? 1.25f : 1.0f;
        look.still = chosen("style.still") == "1";
        return look;
    }

    void set(const std::string& name, const std::string& value) override
    {
        const int index = graphics::settingNamed(name);
        if (index >= 0 && value.empty())
            graphics::forget(std::vector<int>(1, index));
        else if (index >= 0)
            graphics::choose(index, value);
    }

    void showGame(int setting = -1)
    {
        if (setting < 0 || graphics::ofPicture(graphics::setting(setting)))
            m_sharpUntil = GetTickCount64() + 3000;
    }

    void step(const std::string& name, int direction) override
    {
        const int index = graphics::settingNamed(name);
        bool      shows = false;
        if (index < 0 && shaking::step(name, direction, shows))
            return shows ? showGame() : void();
        if (index < 0)
            return shaders::step(name, m_inWorld) ? void() : player::step(name, direction);
        showGame(index);
        const std::vector<std::string> places = placesOf(index);
        if (places.empty())
            return;
        const int last = static_cast<int>(places.size()) - 1;
        const int here = nearest(places, graphics::value(index));
        int next = here + (direction ? direction : 1);
        if (direction == 0 && next > last)          // a click on the value itself goes round
            next = 0;
        if (next >= 0 && next <= last && next != here)
            graphics::choose(index, places[next]);
    }

    std::vector<std::string> presets() override
    {
        std::vector<std::string> names;
        for (int i = graphics::Automatic; i <= graphics::Ultra; ++i)
            names.push_back(graphics::presetName(static_cast<graphics::Preset>(i)));
        return names;
    }
    std::string preset() override { return graphics::presetName(graphics::preset()); }
    std::string automaticPreset() override { return graphics::presetName(graphics::automaticPreset()); }
    void choosePreset(const std::string& name) override
    {
        showGame();
        graphics::choosePreset(graphics::presetNamed(name));
    }
    void forgetAll(const std::string& tab) override
    {
        std::vector<int> own;
        for (int i = 0; i < graphics::settingCount(); ++i)
            if (onTab(tab, graphics::setting(i).group, graphics::setting(i).name) && player::offers(graphics::setting(i).group) && std::strcmp(graphics::setting(i).name, "page.key") != 0)
                own.push_back(i);               // the way back here stays the same
        if (tab == "graphics")
        {
            showGame();
            graphics::choosePreset(graphics::Automatic);
        }
        graphics::forget(own);
        player::reset(tab);
    }

    modernmenu::Status status() override
    {
        const graphics::Status now = graphics::status();
        modernmenu::Status result;
        result.framesPerSecond = m_inWorld ? now.framesPerSecond : 0.0f;    // the menu's rate says nothing
        result.videoMegabytesUsed = now.videoMegabytesUsed;
        result.videoMegabytes = now.videoMegabytes;
        const machinewatch::Load load = machinewatch::now();
        result.processor = load.processor;
        result.processorUse = load.processorUse;
        result.card = graphics::cardName();
        result.cardUse = load.cardUse;
        result.memory = load.memory;
        result.memoryUsed = load.memoryUsed;
        result.memoryOfGame = load.memoryOfGame;
        return result;
    }
    bool confirming(float& secondsLeft) override { return graphics::confirming(secondsLeft); }
    void confirm(bool keep) override { graphics::confirm(keep); }

    std::string keyLabel(const std::string& setting) override
    {
        if (setting == "page.key")
            return modern::keyLabel(openingKey());
        const std::string chosen = graphics::value(graphics::settingNamed(setting));
        if (chosen.empty() && setting == "field.killerKey")
            return "X";
        if (chosen.empty() && setting.compare(0, 6, "radio.") == 0)
            return setting == "radio.yes" ? "Y" : setting == "radio.no" ? "U" : setting == "radio.next" ? "I" : "O";
        if (chosen.empty() && setting.compare(0, 12, "command.key.") == 0)
            return commanding::keyMeant(setting.substr(12));
        return chosen.empty() ? chosen : modern::keyLabel(keyNamed(chosen));
    }
    bool waitsForKey(const std::string& setting) override { return m_waitsForKey == setting; }
    void changeKey(const std::string& setting) override { m_waitsForKey = setting; }

    void open() override
    {
        if (shown || !started || !graphics::active())
            return;
        if (menuLogic && game)
        {
            MenuEvent back;                         // from the menu over a running game: the game is to be seen behind
            back.type = 9;
            menuLogic->getSwiffHost()->pushEvent(back);
        }
        shown = true;
        m_waitsForKey.clear();
        m_softness = 1.0f;
        m_sharpUntil = 0;
        m_softenedAt = seconds();
        player::begin();
        releaseMouse();
    }

    void close() override
    {
        if (!shown)
            return;
        float left;
        if (graphics::confirming(left))
            return;                                 // that question comes first
        shown = false;
        m_waitsForKey.clear();
        if (!paused && !spawns)
            giveBack();
        graphics::writeNow();
        player::end();
    }

private:
    // The game reads the mouse through DirectInput. Let go of it, as MainMenuLogic does, and Windows moves the pointer: from beside the
    // first entry of a page that opens over the game, and from where it is on one that was there before (`stays`), that of a load.
    void releaseMouse(bool stays = false)
    {
        if (menuLogic || m_mouseReleased)
            return;
        static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)->getInputDevice(io::IDFMouse)->deActivate();
        m_mouseReleased = true;
        RECT area;
        if (stays || !m_window || GetForegroundWindow() != m_window || !GetClientRect(m_window, &area))
            return;
        POINT middle = { area.right / 4, area.bottom / 3 };
        ClientToScreen(m_window, &middle);
        SetCursorPos(middle.x, middle.y);
    }

    static int nearest(const std::vector<std::string>& places, const std::string& value)
    {
        int best = 0;
        double distance = 1.0e30;
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            if (graphics::sameValue(places[i], value))
                return static_cast<int>(i);
            const double away = std::fabs(std::atof(places[i].c_str()) - std::atof(value.c_str()));
            if (away < distance)
            {
                distance = away;
                best = static_cast<int>(i);
            }
        }
        return best;
    }

    WPARAM openingKey() const
    {
        const std::string chosen = graphics::value(graphics::settingNamed("page.key"));
        return keyNamed(chosen.empty() ? kDefaultKey : chosen);
    }

    // Where a letter would go if the page did not take it.
    static bool writing()
    {
        return (io::mainConsole && io::mainConsole->getConsoleActive())
            || (hudManager && !menuLogic && (hudManager->isChatActive() || hudManager->isSquadRenameActive()
                                             || hudManager->isSquadCreateActive()));
    }

    bool keyDown(WPARAM key, bool repeated)
    {
        if (!started || !graphics::active())
            return false;
        if (radio::writes() && !shown && !onOwnPage())
        {
            radio::typed(static_cast<int>(key));
            return true;
        }
        if (shown && player::capturing())           // DirectInput answers (player::frame)
        {
            hold(key);
            return true;
        }
        if (shown && !m_waitsForKey.empty())
        {
            if (repeated)
                return true;
            const std::string name = keyName(key);
            if (key == VK_ESCAPE || !name.empty())
            {
                if (!name.empty())
                    graphics::choose(graphics::settingNamed(m_waitsForKey), name);
                m_waitsForKey.clear();
            }
            return true;
        }
        if (!repeated && m_inWorld && !menuLogic && !shown && !paused && !spawns && !writing() && squading::roams())       // docs/controls.md, "The free camera"
        {
            if (keyName(key) == dice::hfe::pages::contents().word("roam.hide"))
                hud::extended::putAway(!hud::extended::hides());
            else if (keyName(key) == dice::hfe::pages::contents().word("roam.glide"))
                viewfield::glide(!viewfield::glides());
        }
        if (!repeated && m_inWorld && !menuLogic && !shown && !paused && !spawns && !writing())
            hud::extended::pressed(keyName(key));   // docs/hud-extended.md; the match gets the key, too
        if (!repeated && m_inWorld && !menuLogic && !shown && !paused && !spawns && !writing() && keyName(key) == graphics::value(graphics::settingNamed("field.key"))
            && !keyName(key).empty())
            m_fieldHidden = !m_fieldHidden;         // the match gets the key, too
        if (!repeated && m_inWorld && !menuLogic && !shown && !paused && !spawns && !writing())
        {
            fighting::key(keyName(key));
            if (radio::key(keyName(key)))
                return true;
        }
        if (key == openingKey() && !repeated && (shown || hasOptions()))
        {
            if (!shown && (writing() || !(m_inWorld ? !menuLogic : inMainMenu())))
                return false;
            // In the main menu a letter may be meant for a name that is being written there.
            if (!shown && menuLogic && ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')))
                return false;
            hold(key);
            shown ? close() : open();
            return true;
        }
        if (onOwnPage())
            return ownKey(key, repeated);
        if (!shown)
            return held();
        float left;
        switch (key)
        {
        case VK_ESCAPE:
            if (repeated)
                break;
            hold(key);
            if (graphics::confirming(left))
                graphics::confirm(false);
            else
                close();
            break;
        case VK_UP:     m_ui ? m_ui->key(modernmenu::Key::Up) : void(); break;
        case VK_DOWN:   m_ui ? m_ui->key(modernmenu::Key::Down) : void(); break;
        case VK_LEFT:   m_ui ? m_ui->key(modernmenu::Key::Left) : void(); break;
        case VK_RIGHT:  m_ui ? m_ui->key(modernmenu::Key::Right) : void(); break;
        case VK_PRIOR:  m_ui ? m_ui->key(modernmenu::Key::PageUp) : void(); break;
        case VK_NEXT:   m_ui ? m_ui->key(modernmenu::Key::PageDown) : void(); break;
        case VK_RETURN: m_ui && !repeated ? m_ui->key(modernmenu::Key::Accept) : void(); break;
        case VK_DELETE: m_ui && !repeated ? m_ui->key(modernmenu::Key::Clear) : void(); break;
        case VK_TAB:
            if (m_ui)
                m_ui->key(GetKeyState(VK_SHIFT) & 0x8000 ? modernmenu::Key::PreviousTab : modernmenu::Key::NextTab);
            break;
        default: break;
        }
        return true;
    }

    bool ownKey(WPARAM key, bool repeated)
    {
        if (!m_ui || (GetKeyState(VK_MENU) & 0x8000))
            return false;                           // Alt+F4 and the like are not for the page
        if (key == VK_ESCAPE)
        {
            // The press that opened the pause page may still be on its way here.
            if (repeated || (paused && GetTickCount64() - m_pausedAt < 250))
                return true;
            hold(key);
            if (m_ui->arranging())
                m_ui->back();
            else if (paused)
                closePause();
            else if (!m_ui->back() && comesIn())
                openPause();                    // from every page, as from the game itself; its own key, its cross and Enter lead back into the match
            return true;
        }
        if (key == VK_RETURN && repeated)
            return true;                            // held down it is one press
        if (key == VK_RETURN && comesIn())
            hold(key);                              // it closes the page, and for the game it is the key that opens it: the same press did both
        if (comesIn() && !m_ui->writes() && !m_ui->arranging() && modern::keyLabel(key) == player::keyOf("scores"))
        {
            m_scoresKey = key;
            return true;
        }
        if (comesIn() && !repeated && !m_ui->writes() && !m_ui->arranging() && modern::keyLabel(key) == player::keyOf("squadScreen"))
        {
            // As with Escape: not the press that opened the page, and the game is not to see the one that closes it, which would open it again.
            if (GetTickCount64() - m_cameAt < 250)
                return true;
            hold(key);
            commanding::leadersKey();
            return true;
        }
        if (comesIn() && !m_ui->writes() && !m_ui->arranging() && !(GetKeyState(VK_CONTROL) & 0x8000) && player::walksWith(static_cast<unsigned int>(key)))
            return true;                            // the map goes with it for as long as it is down: player::walks
        m_ui->keyDown(static_cast<int>(key), (GetKeyState(VK_SHIFT) & 0x8000) != 0, (GetKeyState(VK_CONTROL) & 0x8000) != 0);
        return true;
    }

    void hold(WPARAM key)
    {
        m_heldKey = key;
        m_heldUntil = GetTickCount64() + 100;
    }

    void movePointer(HWND window, int x, int y)
    {
        RECT area;
        if (m_ui && GetClientRect(window, &area) && area.right > 0 && area.bottom > 0)
            m_ui->mouseMove(static_cast<int>(static_cast<long long>(x) * m_width / area.right),
                            static_cast<int>(static_cast<long long>(y) * m_height / area.bottom));
    }

    // Windows' own arrow. Its counter is brought up as far as needed and given back as it was.
    void pointer(bool wanted)
    {
        if (!wanted)
        {
            for (; m_raised > 0; --m_raised)
                ShowCursor(FALSE);
            return;
        }
        CURSORINFO now;
        now.cbSize = sizeof(now);
        if (GetCursorInfo(&now) && !(now.flags & CURSOR_SHOWING) && m_raised < 32)
        {
            ++m_raised;
            while (ShowCursor(TRUE) < 0 && m_raised < 32)
                ++m_raised;
        }
        SetCursor(shape());
    }

public:
    // Windows' own shapes, as large and as dark as the player has them.
    HCURSOR shape() const
    {
        const modernmenu::Cursor wanted = m_ui ? m_ui->cursor() : modernmenu::Cursor::Arrow;
        return LoadCursor(0, wanted == modernmenu::Cursor::Hand ? IDC_HAND : wanted == modernmenu::Cursor::Text ? IDC_IBEAM
                           : wanted == modernmenu::Cursor::Move ? IDC_SIZEALL : IDC_ARROW);
    }

private:
    modernmenu::Ui* ui(void* device)
    {
        if (m_ui || m_failed)
            return m_ui;
        const LARGE_INTEGER zero = {};
        LARGE_INTEGER begun = zero, ended = zero, second = zero;
        QueryPerformanceFrequency(&second);
        QueryPerformanceCounter(&begun);
        char program[MAX_PATH] = "";
        GetModuleFileNameA(0, program, MAX_PATH);
        std::string beside(program);
        beside.erase(beside.find_last_of("\\/") == std::string::npos ? 0 : beside.find_last_of("\\/"));
        std::vector<std::string> folders;
        folders.push_back(hfe::settings->stringGet("GSModDirectory", "mods/bf2") + "/ModernMenu");
        folders.push_back(beside + "/ModernMenu");
        m_ui = uiFactory ? uiFactory(*this, engineGame(), device, folders) : 0;
        m_failed = !m_ui;
        dice::hfe::pages::setLister(blocksOf);
        dice::hfe::pages::setTeller([](const std::string& part) { return dice::hfe::pages::contents().text(part); });
        QueryPerformanceCounter(&ended);
        modern::log(m_ui ? "ready after " + std::to_string((ended.QuadPart - begun.QuadPart) * 1000 / second.QuadPart) + " ms"
                         : std::string("no page of graphics settings; the settings themselves work as before"));
        if (m_failed)
            close();
        return m_ui;
    }

    static std::string blocksOf(const std::string& page);       // pageBuilder.list

    modernmenu::Ui* m_ui = 0;
    bool            m_failed = false;
    bool            m_inWorld = false, m_worldSeen = false;
    bool            m_cornerShown = false;
    int             m_page = -1;                // that of the last frame
    int             m_drawn = -1;               // the same, without the button and the pictures of cards
    float           m_fade = 0.0f;              // how much is left of the picture that fades
    float           m_fadeSeconds = 1.0f;
    double          m_settleFrom = 0.0, m_settleLast = 0.0, m_settleBest = 1.0;     // from: 0 is not now
    int             m_settled = 0;              // pictures that came evenly, one after the other
    char            m_way = 'f';                // it fades, slides away or comes nearer
    double          m_fadedAt = 0.0;            // 0: not begun
    const void*     m_rounds = 0;               // the menu that m_roundOver was read for
    bool            m_roundOver = false;
    ULONGLONG       m_pausedAt = 0;
    ULONGLONG       m_cameAt = 0;           // since when a page over the game is there
    std::string     m_waitsForKey;          // the setting that gets the next key
    bool            m_fieldHidden = false, m_fieldFailed = false;
    bool            m_keysOffered = false;
    bool            m_mouseReleased = false;
    int             m_raised = 0;
    float           m_softness = 0.0f;          // of the game behind the page
    double          m_softenedAt = 0.0;
    ULONGLONG       m_sharpUntil = 0;
    int             m_width = 1, m_height = 1;
    dice::hfe::pages::Layout m_layout;          // how the player has arranged the pages
    std::string     m_layoutFile, m_layoutText;
    bool            m_laid = false;             // it has been read
    bool            m_arrange = false;          // the page behind the options, once they are gone
    int             m_arrangeOn = -1;           // or that one, which is on its way
    ULONGLONG       m_arrangeAt = 0;
    HWND            m_window = 0;
    WPARAM          m_heldKey = 0;
    WPARAM          m_scoresKey = 0;            // held on the page of the spawn
    ULONGLONG       m_heldUntil = 0;
    ULONGLONG       m_usedAt = 0;
    int             m_slowWaits = 0, m_rate = 0, m_limit = 0;       // pace()
    POINT           m_pointed = {};                                 // where the pointer was with the last picture
    ULONGLONG       m_rateAt = 0, m_limitAt = 0;
};

Overlay& overlay()
{
    static Overlay value;
    return value;
}

std::string Overlay::blocksOf(const std::string& page) { return overlay().m_ui ? overlay().m_ui->blocks(page) : std::string("no page has been drawn yet"); }

} // anonymous namespace

void start()
{
    if (!uiFactory || overlay().started || !graphics::active())            // the editor has no pages
        return;
    overlay().started = eventManager->registerEventHandler(static_cast<EventCategory>(11), &overlay(), 0);
    if (overlay().started)
    {
        ordering::begins();
        radio::begins();
    }
    if (overlay().started)
        eventManager->registerEventHandler(ECHud, &overlay(), 0);
}

void stop()
{
    if (!overlay().started)
        return;
    overlay().stop();
    eventManager->unregisterEventHandler(static_cast<EventCategory>(11), &overlay());
    eventManager->unregisterEventHandler(ECHud, &overlay());
    overlay().started = false;
}

bool windowMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return overlay().started && overlay().message(window, message, wParam, lParam);
}

bool holdsInput()
{
    return overlay().started && (overlay().shown || overlay().paused || overlay().waited || overlay().spawns || overlay().held());
}

bool leavesConsole() { return overlay().started && overlay().leavesConsole(); }

bool holdsPointer()
{
    return overlay().started && (overlay().shown || overlay().paused || overlay().waited || overlay().spawns || overlay().onPage());
}

void* arrow(void* original)
{
    return overlay().started && (overlay().shown || overlay().onOwnPage()) ? overlay().shape() : original;
}

bool replacesMenu() { return overlay().replacesMenu(); }
bool pageFades() { return overlay().started && overlay().fades(); }
bool loadsLevel() { return overlay().loadsLevel(); }
void readLoadingInput() { overlay().readLoadingInput(); }
bool loadingInUse() { return overlay().loadingInUse(); }
double pace(double wanted) { return overlay().started ? overlay().pace(wanted) : wanted; }

// Retail turns round and round until it is time for the next picture, which keeps a thread of the processor busy. A timer of Windows that is exact to half a
// millisecond waits for the most of it; the rest is as ever, so that the picture is not late.
void rest(double seconds)
{
    const double kExact = 0.0015;
    static const HANDLE s_timer = CreateWaitableTimerExA(0, 0, 0x00000002, TIMER_ALL_ACCESS);      // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, Windows 10 1803
    if (!s_timer || !(seconds > 2.0 * kExact))
        return YieldProcessor();
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(((std::min)(seconds, 0.1) - kExact) * 1.0e7);
    if (SetWaitableTimer(s_timer, &due, 0, 0, 0, FALSE))
        WaitForSingleObject(s_timer, 200);
}
bool openPause() { return overlay().openPause(); }
void closePause() { overlay().closePause(); }

} // namespace modern
} // namespace hfe
} // namespace dice

#endif

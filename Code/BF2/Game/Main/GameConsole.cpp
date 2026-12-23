// [CHOSEN] Separate translation unit for engine, demo, variable and game console bindings.
// ModuleBF2 registers and unregisters this list. Binding availability and access levels
// differ between dedicated and client images.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/Ids.h"     // IID_IGame - game.radioMessage's interface query
#include "BF2Engine.h"
#include "Game.h"               // operator>>(istream&, TargetChannel&) - game.radioMessage's converter
#include "../IGameServer.h"     // IGameServer::sayAll/sayTeam - game.sayAll/sayTeam's receiver interface
#include "../IGameClient.h"     // demo.* playback commands - the game's client interface
#include "../IGame.h"           // IGame::queryInterface - demo.*'s IGameClient lookup
#include "../Utility/Vars.h"    // vars.set's receiver - Vars::set(std::string, std::string)
#include "../../Scene/Object/PlayerManager.h"   // game.radioMessage's sender - the local human
#include "BF2ClientSeams.h"     // BF2Render::toggleFullscreen - game.toggleFullscreen's target
#if !DEDICATED
#include "SplitStep.h"          // game.splitStep
#include "../../Scene/Object/GridSearch.h"      // game.gridSearch
#endif
#include <string>
#include <utility>

namespace dice {
namespace hfe {

extern BF2Engine* bf2Engine;    // ds:0x8AACBD8 - defined in Core/Globals.cpp

namespace {

// Stands in for the original's file-scope list (ELF 0x8AD45A8). ModuleBF2::init registers it.
const char* const kGameConsoleTag = "hfe.game";

} // namespace

// Engine lifecycle commands share these defaults; hostServer is dedicated-only.
BF2_CONSOLE_OBJECT("bf2Engine", 2, 0)

// hostServer selects server mode and a level (dedicated PE executor 0x412330). The optional second
// argument is the game mode; the one-argument form defaults it to "conquest", as shipped.
namespace {
#if DEDICATED
// ELF 0x08576B10 and dedicated PE 0x00412330 publish this console command.
// BF2.exe uses the name only as a command-line option (reference 0x0040A49C).
void engineHostServer(const std::string& level, const std::string& gameMode = "conquest")
{
    ::dice::hfe::bf2Engine->hostServer(level, gameMode);
}
#endif
// startGame and shutdownGame take no console arguments (PE executors 0x412140 / 0x4121F0); the
// shipped arms call startGame(false, false) and shutdownGame(true).
void engineStartGame()
{
    ::dice::hfe::bf2Engine->startGame(false, false);
}
void engineShutdownGame()
{
    ::dice::hfe::bf2Engine->shutdownGame(true);
}
} // namespace

#if !DEDICATED
// playMovie takes a filename and flag. Flag 1 prevents skipping; other flags
// allow it. The binding requires a live engine.
namespace {
void enginePlayMovie(const std::string& name, int flag)
{
    ::dice::hfe::bf2Engine->playMovie(name, flag);      //  tests nothing but the count; the
}                                                       //   null case is isObjectActive's, upstream
} // namespace
// BF2.exe 0x435738: capture the name and flag before publishing the void result.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(playMovie, enginePlayMovie, ::dice::hfe::bf2Engine != 0, std::string, int, kGameConsoleTag)
#endif

// Game console methods at access level 2.
BF2_CONSOLE_OBJECT("Game", 2, 0)

// game.radioMessage resolves IGame and forwards the local player with the selected channel/message.
// The local player may be null. Empty channel extraction retains the previous value
// in this binding, whereas the retail converter resets it to TCGlobal.
namespace {
// BF2.exe 0x00434808.
IGame* queryGame()                                      //  [CHOSEN] name
{
    return ::dice::hfe::game
        ? static_cast<IGame*>(::dice::hfe::game->queryInterface(IID_IGame)) : 0;
}

// BF2.exe 0x0043492B.
void gameRadioMessage(TargetChannel channel, std::string message)  //  [CHOSEN] name
{
    if (queryGame())
        queryGame()->radioMessage(channel, message,
                                  world::playerManager->getLocalHumanPlayer(), 0, true, false);
}
} // namespace
// ELF ConsoleClass232, initializer 0x08570840, executor 0x085726A0, gate 0x08572560.
// BF2.exe constructor 0x4347B5, executor 0x434821, gate 0x434A8D: query IGame and unload it.
// BF2.exe 0x00434A8D.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(unload, queryGame()->unload, bool, queryGame() != 0, kGameConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(radioMessage, gameRadioMessage, true, TargetChannel, std::string, kGameConsoleTag)

// Reads or writes the active game's simulation rate. Server writes have no effect;
// client writes apply during demo playback. Availability requires a valid game interface.
namespace {
void gameSetSimulationRate(int rate)                    //  / PE 434AE6 SET arm [CHOSEN] name
{
    queryGame()->setSimulationRate(rate);
}
} // namespace
BF2_CONSOLE_PROPERTY_FN(simulationRate, int, queryGame() != 0, queryGame()->getSimulationRate(),
                        gameSetSimulationRate, kGameConsoleTag)

// game.sayAll / game.sayTeam are file-static methods on the access-level-1 Game object (dedicated
// PE defaults 0x759920, ctors 0x410E60 / 0x411040, vtable off_785128 / off_7851B8). The shared
// gate 0x411170 requires IGameServer from the game interface; the executors (0x410F50 / 0x4111A0)
// re-resolve it and call the interface's sayAll / sayTeam, discarding the bool result.
BF2_CONSOLE_OBJECT("Game", 1, 0)
namespace {
// BF2.exe 0x00434BB6.
IGameServer* queryGameServer()                          //  [CHOSEN] name
{
    return ::dice::hfe::game
        ? static_cast<IGameServer*>(::dice::hfe::game->queryInterface(IID_IGameServer)) : 0;
}

void gameSayAll(const std::string& text) { queryGameServer()->sayAll(text); }
void gameSayTeam(int team, const std::string& text) { queryGameServer()->sayTeam(team, text); }
} // namespace
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(sayAll, gameSayAll, queryGameServer() != 0,
                                   std::string, kGameConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sayTeam, gameSayTeam, queryGameServer() != 0,
                                   int, std::string, kGameConsoleTag)

// ELF defaults 0x08571937 / executor 0x085742F0; dedicated PE defaults 0x00759920 /
// constructor 0x004112D0; BF2.exe constructor 0x00434E10: Game.lockFps, access 1.
BF2_CONSOLE_OBJECT("Game", 1, 0)

// game.lockFps - PE ctor 0x434E10; the ELF also names it game.lockFps.
BF2_CONSOLE_PROPERTY(lockFps, int, ::dice::hfe::bf2Engine, setLockFPS, getLockFPS, kGameConsoleTag)

// Controls the Alt+Enter gate, initially disabled. Requires a live engine.
// ELF 0x08574850, client PE 0x00434FD2 and dedicated PE 0x004115D0 store/read one bool.
BF2_CONSOLE_PROPERTY(allowToggleFullscreen, bool, ::dice::hfe::bf2Engine, setAllowToggleFullscreen,
                     getAllowToggleFullscreen, kGameConsoleTag)

#if !DEDICATED
// [CHOSEN, not recovered] docs/split-step.md: game.splitStep 0|1, open to the line typed in the game, like game.lockFps.
BF2_CONSOLE_PROPERTY_FN(splitStep, bool, true, ::dice::hfe::SplitStep::isEnabled(), ::dice::hfe::SplitStep::setEnabled,
                        kGameConsoleTag)
// [CHOSEN, not recovered] docs/grid-search.md: game.gridSearch 0|1, for a mod's .con and the line typed in the game, like game.lockFps.
BF2_CONSOLE_PROPERTY_FN(gridSearch, bool, true, ::dice::hfe::world::gridsearch::isEnabled(),
                        ::dice::hfe::world::gridsearch::setEnabled, kGameConsoleTag)
#endif

// game.toggleFullscreen - PE ctor 0x435015: type 0, argc 0, "void", static. isObjectActive 0x435067
// `bf2Engine->bf2Render != 0` - bf2Engine itself NOT tested; executor 0x435076: argc must be 0,
// hasReturnValue cleared, then bf2Engine->bf2Render (+0x18, NOT the g_bf2Render global) vslot +0x20
// toggleFullscreen, its result discarded (0x435090).
namespace {
void gameToggleFullscreen()
{
    ::dice::hfe::bf2Engine->getBF2Render()->toggleFullscreen();
}
} // namespace
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(toggleFullscreen, gameToggleFullscreen,
                                   ::dice::hfe::bf2Engine->getBF2Render() != 0, kGameConsoleTag)

// ELF ModuleBF2 instance order: Game commands, Vars.set, Demo, then bf2Engine.
BF2_CONSOLE_OBJECT("Vars", 2, 0)
BF2_CONSOLE_METHOD_2(set, ::dice::hfe::Vars::set, std::string, std::string, kGameConsoleTag)

// demo.recordDemo / demo.stopRecording - dedicated PE defaults 0x759A2E ("demo", access 1,
// category 0); ctors 0x411970 / 0x411B40 (vtable off_785498 / off_785528), both file-static and
// returning "void". The shared gate 0x4113C0 is `dword_837F9C != 0` (bf2Engine); executors
// 0x411A60 / 0x411BD0 call BF2Engine::recordDemo / stopRecording (PE 0x402A50 / 0x4026F0).
// BF2.exe registers the same pair (ctors 0x43525C / 0x435381, gate 0x435440 `bf2Engine != 0`,
// executors 0x4352CD / 0x4353D3) and five playback commands, below.
BF2_CONSOLE_OBJECT("Demo", 1, 0)
namespace {
void demoRecord(const std::string& name) { ::dice::hfe::bf2Engine->recordDemo(name); }
void demoStopRecording() { ::dice::hfe::bf2Engine->stopRecording(); }
} // namespace
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(recordDemo, demoRecord, ::dice::hfe::bf2Engine != 0,
                                   std::string, kGameConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(stopRecording, demoStopRecording, ::dice::hfe::bf2Engine != 0,
                                   kGameConsoleTag)

// The battlerecorder playback commands the HUD roses run (HudElementsDemoRecComm.con /
// HudElementsDemoCameraComm.con). BF2.exe ctors 0x4353EE..0x435639, all "void":
// - demo.shutdownDemo: gate 0x435440 `bf2Engine != 0`, executor 0x43544C -> BF2Engine::shutdownDemo
//   (PE 0x404A70);
// - demo.restartDemo / togglePlayerDemo(bool) / toggleCameraDemo / toggleDemoPauseOrPlay: gate
//   0x4354B9 `client != 0`, executors 0x4354C5 / 0x43559F / 0x43561D / 0x43568B call IGameClient
//   +0x48 / +0x4C / +0x50 / +0x5C on the game's IGameClient (0x402F70: `game ?
//   game->queryInterface(IID_IGameClient) : 0`, re-queried by the executor).
// Dedicated PE 0x00411C80/0x00411D30/0x00411EB0/0x00411FC0/0x00412080 and ELF
// 0x08575820/0x085759F0/0x08575DA0/0x08575FB0/0x085761A0 register the same five commands.
// The ELF registers the same bindings: shutdown 0x08575820, playback
// 0x085759F0/0x08575DA0/0x08575FB0/0x085761A0, with defaults 1/0 then 2/0.
namespace {
// BF2.exe 0x00402F70; bf2_w32ded.exe 0x00424E80.
IGameClient* demoGameClient()
{
    return ::dice::hfe::game
        ? static_cast<IGameClient*>(::dice::hfe::game->queryInterface(IID_IGameClient)) : 0;
}
void demoShutdown() { ::dice::hfe::bf2Engine->shutdownDemo(); }
void demoRestart() { demoGameClient()->restartDemo(); }
void demoTogglePlayer(bool next) { demoGameClient()->demoSwitchPlayer(next); }
void demoToggleCamera() { demoGameClient()->demoNextCamera(); }
void demoTogglePauseOrPlay() { demoGameClient()->togglePause(); }
} // namespace
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(shutdownDemo, demoShutdown, ::dice::hfe::bf2Engine != 0,
                                   kGameConsoleTag)
// ELF defaults 0x08570F76.
BF2_CONSOLE_OBJECT("demo", 2, 0)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(restartDemo, demoRestart, demoGameClient() != 0, kGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(togglePlayerDemo, demoTogglePlayer, demoGameClient() != 0, bool,
                                   kGameConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(toggleCameraDemo, demoToggleCamera, demoGameClient() != 0,
                                   kGameConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(toggleDemoPauseOrPlay, demoTogglePauseOrPlay, demoGameClient() != 0,
                                   kGameConsoleTag)

BF2_CONSOLE_OBJECT("bf2Engine", 2, 0)
BF2_CONSOLE_METHOD_0_ACTIVE(startGame, engineStartGame, ::dice::hfe::bf2Engine != 0,
                            kGameConsoleTag)
BF2_CONSOLE_METHOD_0_ACTIVE(shutdownGame, engineShutdownGame, ::dice::hfe::bf2Engine != 0,
                            kGameConsoleTag)
#if DEDICATED
BF2_CONSOLE_METHOD_1_2_DISCARD_ACTIVE(hostServer, engineHostServer, bool, ::dice::hfe::bf2Engine != 0,
                              std::string, std::string, kGameConsoleTag)
#endif
// Handed to the console registry by ModuleBF2::init, the way the original registers 0x8AD45A8.
ConsoleObjectList& gameConsoleObjects()
{
    return consoleBindingList(kGameConsoleTag);
}

} // namespace hfe
} // namespace dice

// ELF 0x08570AC5: final defaults of this original TU.
BF2_CONSOLE_OBJECT("bf2Engine", 2, 0)

// [CHOSEN, not recovered] See CameraEngine.h and docs/screens.md.
#include "CameraEngine.h"

#include "CameraBook.h"

#include "../Functions/ModLog.h"
#include "../GameServer/GameServer.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Command/CommandServer.h"
#include "../Objects/ControlPointTemplate.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Core/WeakPtr.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"
#if !DEDICATED
#include "../IEventListener.h"
#include "../GameClient/GameClient.h"
#include "../GraphicsSettingsEngine.h"
#include "../Main/ViewNow.h"
#include "../Command/CommandEngine.h"
#include "../Command/CommandLink.h"
#include "../Common/OpenBF2Channel.h"
#include "../Squads/SquadEngine.h"
#include "../Vision/VisionEngine.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SmartItf.h"
#include "../../Core/EventManager.h"
#include "../../GeomMisc/MenuRend/IMemeTexture.h"
#include "../../RendMisc/SecondView.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <unordered_map>

namespace dice {
namespace hfe {
namespace cameras {

namespace {

struct Stand                                        // a camera in the world
{
    WeakPtr<world::IObject> object;
    Lens                    lens;
    std::string             key;                    // its name in small letters: a level may have hundreds of them
};

struct Board                                        // a screen in the world
{
    WeakPtr<world::IObject> object;
    Display                 display;
    int                     by = 0;                 // so many steps on, by his own key
    bool                    live = false;
    float                   far = 1.0e9f;           // metres to him
    float                   corners[4][3];
};

struct State
{
    CameraBook                                                      book;
    std::map<const world::IObject*, std::string>                    names;      // that a level has given
    std::map<const world::IObject*, std::vector<std::string> >      shown;
    Kept                                                            kept;       // of those that the game has replaced
    std::set<const Kept::One*>                                      found;      // which of them stand there; over the network they come some time after the level
    std::vector<Stand>                                              stands;
    std::vector<Board>                                              boards;
    bool                                                            looked = false;
    double                                                          lookedAt = 0.0, again = 5.0;
    std::map<int, std::string>                                      asks;       // on the server: who looks through which
} s;

double clock() { return g_system ? g_system->getExactTime() : 0.0; }

float metres(const float* a, const float* b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

// What has been destroyed shows and sees nothing until it is repaired.
bool works(world::IObject* object)
{
    if (!object)
        return false;
    world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(object));
    return !armor || armor->getMaxHitPoints() <= 0.0f || armor->getHitPoints() > 0.0f;
}

void take(world::IObject& object, const Model& model, std::vector<Stand>& stands, std::vector<Board>* boards)
{
    const auto            named = s.names.find(&object);
    const Vec3            at = object.getAbsolutePosition();
    const float           place[3] = { at.x, at.y, at.z };
    const Kept::One* const kept = s.kept.find(object.getTemplate()->getName(), place);
    if (kept)
        s.found.insert(kept);
    const std::string     called = named != s.names.end() ? named->second : kept ? kept->name : std::string();
    for (std::size_t i = 0; i < model.lenses.size(); ++i)
    {
        Stand one;
        one.object = object.getWeakPtr();
        one.lens = model.lenses[i];
        if (!called.empty())
            one.lens.name = model.lenses.size() == 1 ? called : called + "." + one.lens.name;
        one.key = small(one.lens.name);
        stands.push_back(one);
    }
    if (!boards)
        return;
    const auto shows = s.shown.find(&object);
    for (const Display& display : model.displays)
    {
        Board one;
        one.object = object.getWeakPtr();
        one.display = display;
        if (shows != s.shown.end())
            one.display.cameras = shows->second;
        else if (kept && !kept->shows.empty())
            one.display.cameras = kept->shows;
        boards->push_back(one);
    }
}

// All that stands in the level. It is looked through once; again only when something of it is gone, and then more and more rarely.
void look()
{
    const double now = clock();
    bool         gone = !s.looked || static_cast<int>(s.found.size()) < s.kept.count();
    for (const Stand& one : s.stands)
        gone = gone || !one.object.get();
    for (const Board& one : s.boards)
        gone = gone || !one.object.get();
    if (!gone || !world::objectManager || (s.looked && now >= s.lookedAt && now - s.lookedAt < s.again))
        return;
    s.again = s.looked ? (std::min)(120.0, s.again * 2.0) : 5.0;
    s.looked = true;
    s.lookedAt = now;
    std::map<const world::IObject*, int> steps;
    for (const Board& one : s.boards)
        steps[one.object.get()] = one.by;
    s.stands.clear();
    s.boards.clear();
    s.found.clear();
    std::unordered_map<const world::IObjectTemplate*, const Model*> known;
    for (const std::pair<const unsigned int, world::IObject*>& one : world::objectManager->getAllObjectsFromGrid())
    {
        const world::IObjectTemplate* const made = one.second ? one.second->getTemplate() : 0;
        if (!made)
            continue;
        const auto there = known.find(made);
        const Model* const model = there != known.end() ? there->second : (known[made] = s.book.of(made->getName()));
        if (model)
            take(*one.second, *model, s.stands, &s.boards);
    }
    for (Board& one : s.boards)
        if (steps.count(one.object.get()))
            one.by = steps[one.object.get()];
    modlog::note("Screens: " + std::to_string(s.stands.size()) + " cameras and " + std::to_string(s.boards.size()) + " screens stand in this level");
}

const Stand* standOf(const std::vector<Stand>& all, const std::string& name)
{
    const std::string wanted = small(name);
    for (const Stand& one : all)
        if (one.key == wanted)
            return &one;
    return 0;
}

// Which side the flag beside it belongs to; 0: no flag is near, or nobody has it.
int sideOf(const Vec3& at)
{
    const std::map<unsigned int, world::IObject*>* const all = gameLogic ? gameLogic->getControlPointMap() : 0;
    int   side = 0;
    float nearest = 150.0f;
    if (all)
        for (const std::pair<const unsigned int, world::IObject*>& one : *all)
        {
            world::IControlPoint* const flag = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : 0;
            if (!flag)
                continue;
            const Vec3  there = one.second->getAbsolutePosition();
            const float far = std::hypot(there.x - at.x, there.z - at.z);
            if (far < nearest)
            {
                nearest = far;
                side = flag->getTeam();
            }
        }
    return side;
}

bool mayLook(const Stand& stand, const world::IPlayer& player)
{
    world::IObject* const object = stand.object.get();
    return works(object) && (!stand.lens.ownSide || sideOf(object->getAbsolutePosition()) == player.getTeam());
}

#if !DEDICATED

struct Sheet                                        // a picture that something is drawn onto
{
    geom::IMemeTexture* texture = 0;
    int                 wide = 0, high = 0;
    double              drawn = -1.0, asked = -1.0;
    float               rate = 12.0f;
};

struct Here
{
    std::map<std::string, Sheet> pictures;          // of cameras, by their names in small letters
    std::map<std::string, Sheet> layers;            // of layers of the HUD
    std::vector<Stand>           rideStands;        // of the vehicle that he sits in
    std::vector<Board>           rideBoards;
    WeakPtr<world::IObject>      ride;
    std::string                  told, served;      // to the server, and what it has answered
    std::string                  before;            // the one that it served until then: what it sees is still known for a moment
    double                       servedAt = -1.0;
    double                       toldAt = -1.0, screenAt = -1.0;       // screenAt: a screen before him has asked for one in this picture
    bool                         answers = false;
    std::vector<WorldScreen>     quads;
    double                       at = 0.0;
} s_here;

bool hostsHere() { return gameLogic && gameLogic->isServer(); }

// How often the screens are drawn anew, and whether at all: a part of what they ask for.
float liveliness()
{
    static const int s_setting = graphics::settingNamed("screens.live");
    const std::string value = s_setting < 0 ? std::string("full") : graphics::value(s_setting);
    if (value == "auto")
    {
        const graphics::Preset chosen = graphics::preset(), now = chosen == graphics::Automatic ? graphics::automaticPreset() : chosen;
        return now == graphics::Low ? 0.0f : now == graphics::Medium ? 0.5f : 1.0f;
    }
    return value == "half" ? 0.5f : value == "still" ? 0.0f : 1.0f;
}

geom::IMemeTexture* made(Sheet& sheet, int wide, int high)
{
    if (sheet.texture && sheet.wide == wide && sheet.high == high)
        return sheet.texture;
    if (!sheet.texture)
        sheet.texture = static_cast<geom::IMemeTexture*>(classManager->createInstance(geom::CID_MemeTexture, geom::IID_IMemeTexture, 0));
    else
        sheet.texture->releaseTexture();
    const geom::MemePixels* const pixels = sheet.texture ? static_cast<const geom::MemePixels*>(sheet.texture->queryInterface(geom::kPixelsQuery)) : 0;
    if (!pixels || !pixels->target || !pixels->target(sheet.texture, wide, high))
        return 0;
    sheet.wide = wide;
    sheet.high = high;
    sheet.drawn = -1.0;
    return sheet.texture;
}

const Stand* standNow(const std::string& name)
{
    const Stand* const own = standOf(s_here.rideStands, name);
    return own ? own : standOf(s.stands, name);
}

std::string shownOn(const Board& board, double ahead = 0.0)
{
    const int count = static_cast<int>(board.display.cameras.size());
    return count ? board.display.cameras[static_cast<std::size_t>((shownAt(count, board.display.every, s_here.at + ahead) + board.by) % count)] : std::string();
}

// The server has it for him. The next one is asked for before its turn comes, so the one that is still shown stays known for that long.
const double kAhead = 0.6;
bool isServed(const std::string& name)
{
    const std::string wanted = small(name);
    return hostsHere() || wanted == small(s_here.served) || (wanted == small(s_here.before) && s_here.at >= s_here.servedAt && s_here.at - s_here.servedAt < 2.0 * kAhead);
}

float strengthOf(const std::string& name)
{
    const Stand* const stand = standNow(name);
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!stand || !self || !mayLook(*stand, *self))
        return 0.0f;
    if (standOf(s_here.rideStands, name))                   // his own vehicle: no server between them
        return 1.0f;
    if (!isServed(name))
        return 0.0f;
    const command::JamState& jam = command::state().jam;
    return jam.camera || jam.map ? 0.12f : 1.0f;            // where the enemy jams, little of it comes through
}

void lookIntoRide()
{
    world::IPlayer* const self = world::playerManager->getLocalHumanPlayer();
    world::IObject* const seat = self && self->getIsAlive() ? self->getVehicle() : 0;
    world::IObject* const ride = seat && seat != self->getDefaultVehicle() ? world::getRootParent(seat) : 0;
    if (ride == s_here.ride.get())
        return;
    s_here.ride = ride ? ride->getWeakPtr() : WeakPtr<world::IObject>();
    s_here.rideStands.clear();
    s_here.rideBoards.clear();
    std::vector<world::IObject*> next(1, ride);
    for (int i = 0; ride && !next.empty() && i < 2000; ++i)
    {
        world::IObject* const one = next.back();
        next.pop_back();
        if (const Model* const model = one->getTemplate() ? s.book.of(one->getTemplate()->getName()) : 0)
            take(*one, *model, s_here.rideStands, &s_here.rideBoards);
        for (world::IObject* child = one->getChild(); child; child = child->getSibling())
            next.push_back(child);
    }
}

void place(Board& board, const Vec3& eye)
{
    world::IObject* const object = board.object.get();
    board.live = false;
    board.far = 1.0e9f;
    if (!works(object))
        return;
    cornersOf(board.display, object->getAbsoluteTransformation().m, board.corners);
    const float from[3] = { eye.x, eye.y, eye.z };
    if (!isBefore(board.corners, from))
        return;
    float middle[3];
    for (int i = 0; i < 3; ++i)
        middle[i] = 0.5f * (board.corners[0][i] + board.corners[3][i]);
    board.far = metres(middle, from);
    bool  seen = false;
    float x = 0.0f, y = 0.0f;
    for (int i = 0; i < 4 && !seen; ++i)
        seen = viewnow::place(Vec3{ board.corners[i][0], board.corners[i][1], board.corners[i][2] }, x, y) && x > -0.6f && x < 1.6f && y > -0.6f && y < 1.6f;
    board.live = board.far <= board.display.range && (seen || board.far < 1.5f * board.display.width);
}

void ask(const std::string& name)
{
    if (hostsHere() || !(openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_SIGHTS))
        return;
    const bool changed = small(name) != small(s_here.told);
    if (!changed && (name.empty() || (s_here.at >= s_here.toldAt && s_here.at - s_here.toldAt < 3.0)))        // the server forgets who has not asked for a while
        return;
    if (changed && s_here.at >= s_here.toldAt && s_here.at - s_here.toldAt < 0.4)
        return;
    GameClient* const client = game ? static_cast<GameClient*>(static_cast<IGameClient*>(game->queryInterface(IID_IGameClient))) : 0;
    if (!client)
        return;
    const std::string text = "v 1\n" + name;
    client->sendBlock(kAskBlock, text.data(), static_cast<int>(text.size()));
    s_here.told = name;
    s_here.toldAt = s_here.at;
}

// The renderer asks for the picture that is due most, one at the most in each picture of the game.
void answer(SecondView& wanted)
{
    const float lively = liveliness();
    Sheet*      best = 0;
    const Stand* through = 0;
    double      due = 1.0;
    for (std::pair<const std::string, Sheet>& one : s_here.pictures)
    {
        Sheet& sheet = one.second;
        if (sheet.asked < 0.0 || s_here.at - sheet.asked > 0.3 || s_here.at < sheet.asked || !sheet.texture)
            continue;
        const Stand* const stand = standNow(one.first);
        if (!stand || strengthOf(one.first) <= 0.0f)
            continue;
        const double waits = sheet.drawn < 0.0 || s_here.at < sheet.drawn ? 1.0e9 : (s_here.at - sheet.drawn) * (lively > 0.0f ? sheet.rate * lively : 0.2f);
        if (waits >= due)
        {
            due = waits;
            best = &sheet;
            through = stand;
        }
    }
    if (!best)
        return;
    best->drawn = s_here.at;
    const Lens& lens = through->lens;
    wanted.onto = best->texture;
    wanted.width = best->wide;
    wanted.height = best->high;
    eyeOf(lens, through->object.get()->getAbsoluteTransformation().m, s_here.at, wanted.place);
    wanted.field = upFrom(lens.field, static_cast<float>(best->wide) / static_cast<float>(best->high));
    wanted.reach = lens.reach;
    wanted.looks = lens.lens > 0.0f || lens.grain > 0.0f || lens.lines > 0.0f || lens.grey > 0.0f;
    wanted.look.lens = 1.3f * lens.lens;
    wanted.look.fringe = 0.03f * lens.lens;
    wanted.look.corners = 2.0f * lens.lens;
    wanted.look.grain = 0.9f * lens.grain;
    wanted.look.lines = 1.2f * lens.lines;
    wanted.look.grey = lens.grey;
    wanted.look.time = static_cast<float>(std::fmod(s_here.at, 3600.0));
    if (!lens.vision.empty())
        vision::through(lens.vision, lens.reach, wanted.place, wanted.sees);
}

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id == kSecondViewEvent && data)
            answer(*static_cast<SecondView*>(data));
        if (id == kWorldScreensEvent && data)
        {
            WorldScreens& screens = *static_cast<WorldScreens*>(data);
            screens.all = s_here.quads.data();
            screens.count = static_cast<int>(s_here.quads.size());
            screens.time = static_cast<float>(std::fmod(s_here.at, 3600.0));
        }
    }
} s_answers;
bool s_started = false;

Board* nearest(const std::string* layer)
{
    Board* best = 0;
    for (std::vector<Board>* const all : { &s_here.rideBoards, &s.boards })
        for (Board& one : *all)
            if (one.live && (!layer || small(one.display.layer) == small(*layer)) && (!best || one.far < best->far))
                best = &one;
    return best;
}

#endif // !DEDICATED

} // anonymous namespace

void says(const std::string& model, const std::string& line, const std::vector<std::string>& words)
{
    std::string complaint;
    if (!s.book.says(model, line, words, complaint))
        modlog::wrong("%s: ObjectTemplate.%s of %s: %s", modlog::where().c_str(), line.c_str(), model.c_str(), complaint.c_str());
    s.looked = false;
}

void called(world::IObject& object, const std::string& name)
{
    s.names[&object] = name;
    s.looked = false;
}

void shows(world::IObject& object, const std::vector<std::string>& names)
{
    s.shown[&object] = names;
    s.looked = false;
}

void replaced(world::IObject& object)
{
    const auto name = s.names.find(&object);
    const auto shows = s.shown.find(&object);
    if (name == s.names.end() && shows == s.shown.end())
        return;
    const Vec3 at = object.getAbsolutePosition();
    Kept::One  one;
    one.model = object.getTemplate()->getName();
    one.at[0] = at.x;
    one.at[1] = at.y;
    one.at[2] = at.z;
    if (name != s.names.end())
    {
        one.name = name->second;
        s.names.erase(name);
    }
    if (shows != s.shown.end())
    {
        one.shows = shows->second;
        s.shown.erase(shows);
    }
    s.found.clear();                                        // the list moves
    s.kept.keep(one);
    s.looked = false;
}

void levelEnds()
{
    s = State();
#if !DEDICATED
    s_here.rideStands.clear();
    s_here.rideBoards.clear();
    s_here.ride = WeakPtr<world::IObject>();
    s_here.quads.clear();
    for (std::map<std::string, Sheet>* const all : { &s_here.pictures, &s_here.layers })
    {
        for (std::pair<const std::string, Sheet>& one : *all)
            if (one.second.texture)
            {
                one.second.texture->releaseTexture();
                one.second.texture->release();
            }
        all->clear();
    }
#endif
}

// He stands before a screen that shows it: nobody reads all cameras of a level from anywhere.
bool standsBefore(world::IPlayer& player, const std::string& camera)
{
    world::IObject* const body = player.getIsAlive() ? player.getVehicle() : 0;
    if (!body)
        return false;
    const Vec3  at = body->getAbsolutePosition();
    const float from[3] = { at.x, at.y, at.z };
    for (const Board& one : s.boards)
    {
        world::IObject* const object = one.object.get();
        bool                  has = false;
        for (const std::string& name : one.display.cameras)
            has = has || small(name) == small(camera);
        if (!has || !works(object))
            continue;
        const Vec3  there = object->getAbsolutePosition();
        const float to[3] = { there.x, there.y, there.z };
        if (metres(from, to) < one.display.range + 15.0f)
            return true;
    }
    return false;
}

void askReceived(world::IPlayer* player, const void* data, unsigned int size)
{
    if (!player || !data || size > 200 || s.book.empty())
        return;
    const std::string text(static_cast<const char*>(data), size);
    if (text.compare(0, 4, "v 1\n") != 0)
        return;
    const std::string name = text.substr(4);
    look();
    const Stand* const stand = name.empty() ? 0 : standOf(s.stands, name);
    const bool        good = stand && standsBefore(*player, name) && mayLook(*stand, *player);
    const std::string answer = "v 1\n" + (good ? name : std::string());
    if (good)
        s.asks[player->getId()] = small(name);
    else
        s.asks.erase(player->getId());
    GameServer* const server = game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0;
    if (server && server->getClient(player->getId()) && server->knowsKits(player->getId()))
        server->sendDataBlock(player->getId(), kAnswerBlock, answer.data(), static_cast<unsigned int>(answer.size()), true);
}

bool watched(world::IPlayer& player, Vec3& place, float& reach)
{
    if (s.asks.empty())
        return false;
    const auto there = s.asks.find(player.getId());
    const Stand* const stand = there == s.asks.end() ? 0 : standOf(s.stands, there->second);
    if (!stand || !mayLook(*stand, player) || !standsBefore(player, there->second))      // also when his side does not say that he has gone
        return false;
    place = stand->object.get()->getAbsolutePosition();
    reach = stand->lens.reach;
    return true;
}

void playerLeft(int player) { s.asks.erase(player); }

#if !DEDICATED

void started()
{
    if (!s_started && eventManager)
        s_started = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_answers, 0);
}

void stopped()
{
    if (s_started && eventManager)
        eventManager->unregisterEventHandler(static_cast<EventCategory>(11), &s_answers);
    s_started = false;
}

void joins()
{
    s_here.told.clear();
    s_here.served.clear();
    s_here.before.clear();
    s_here.toldAt = -1.0;
}

void answerReceived(const void* data, unsigned int size)
{
    const std::string text(data ? static_cast<const char*>(data) : "", data ? size : 0u);
    if (text.compare(0, 4, "v 1\n") != 0 || small(text.substr(4)) == small(s_here.served))
        return;
    s_here.before = s_here.served;
    s_here.served = text.substr(4);
    s_here.servedAt = s_here.at;
}

void frame()
{
    s_here.quads.clear();
    if (s.book.empty() || !world::playerManager || !viewnow::sight().known)
        return;
    started();
    s_here.at = clock();
    look();
    lookIntoRide();
    const float* const camera = viewnow::sight().camera.m;
    const Vec3         eye = { camera[12], camera[13], camera[14] };
    std::vector<Board*> near;
    for (std::vector<Board>* const all : { &s_here.rideBoards, &s.boards })
        for (Board& one : *all)
        {
            place(one, eye);
            if (one.far < 4.0f * one.display.range + 20.0f)
                near.push_back(&one);
        }
    std::sort(near.begin(), near.end(), [](const Board* a, const Board* b) { return a->far < b->far; });
    if (near.size() > 24)
        near.resize(24);
    int  live = 0;
    bool asked = false;
    for (Board* const board : near)
    {
        const std::string name = shownOn(*board);
        const float       strength = name.empty() ? 1.0f : strengthOf(name);
        if (board->live && !name.empty() && ++live <= 3)                // more than three at once are not drawn anew
        {
            Sheet& sheet = s_here.pictures[small(name)];
            if (made(sheet, board->display.wide, board->display.high))
                sheet.asked = s_here.at;
            sheet.rate = board->display.rate;
            if (!asked && !standOf(s_here.rideStands, name))
            {
                const std::string next = shownOn(*board, kAhead);
                ask(standOf(s_here.rideStands, next) ? name : next);
                asked = true;
                s_here.screenAt = s_here.at;
            }
        }
        const auto picture = board->display.layer.empty() ? s_here.pictures.find(small(name)) : s_here.layers.find(small(board->display.layer));
        const bool there = picture != (board->display.layer.empty() ? s_here.pictures.end() : s_here.layers.end()) && picture->second.texture && picture->second.drawn >= 0.0;
        WorldScreen quad;
        std::copy(&board->corners[0][0], &board->corners[0][0] + 12, &quad.corners[0][0]);
        quad.picture = there ? picture->second.texture : 0;
        quad.light = board->display.light;
        quad.noise = name.empty() || !board->display.layer.empty() ? 0.0f : 1.0f - strength;
        quad.torn = quad.noise > 0.02f ? (std::min)(1.0f, quad.noise * 1.5f) : 0.0f;
        s_here.quads.push_back(quad);
    }
    if (!asked)
        ask(std::string());
}

Signal signalOf(const std::string& name)
{
    Signal             signal;
    const Stand* const stand = standNow(name);
    signal.there = stand != 0;
    signal.name = stand ? stand->lens.name : name;
    signal.strength = strengthOf(name);
    return signal;
}

geom::IMemeTexture* pictureOf(const std::string& name, Signal& signal)
{
    signal = Signal();
    if (name.empty() || s.book.empty())
        return 0;
    signal = signalOf(name);
    if (!signal.there)
        return 0;
    Sheet& sheet = s_here.pictures[small(name)];
    if (!sheet.texture && !made(sheet, 512, 288))
        return 0;
    sheet.asked = s_here.at;
    if (!standOf(s_here.rideStands, name) && s_here.screenAt != s_here.at)          // the screen that he stands before goes first: he has one at a time
        ask(name);
    return sheet.drawn >= 0.0 ? sheet.texture : 0;
}

bool front(Front& front)
{
    const Board* const board = s.book.empty() ? 0 : nearest(0);
    if (!board)
        return false;
    front.camera = shownOn(*board);
    front.strength = front.camera.empty() ? 1.0f : strengthOf(front.camera);
    front.count = static_cast<int>(board->display.cameras.size());
    front.number = 1;
    for (int i = 0; i < front.count; ++i)
        if (board->display.cameras[static_cast<std::size_t>(i)] == front.camera)
            front.number = i + 1;
    return true;
}

geom::IMemeTexture* sheetOf(const std::string& layer, int& width, int& height)
{
    const Board* const board = s.book.empty() ? 0 : nearest(&layer);
    if (!board)
        return 0;
    Sheet& sheet = s_here.layers[small(layer)];
    if (!made(sheet, board->display.wide, board->display.high))
        return 0;
    sheet.drawn = s_here.at;
    width = sheet.wide;
    height = sheet.high;
    return sheet.texture;
}

bool nextCamera()
{
    Board* const board = s.book.empty() ? 0 : nearest(0);
    if (!board || board->far > 6.0f || board->display.cameras.size() < 2)
        return false;
    const float* const camera = viewnow::sight().camera.m;
    if (!looksAt(board->corners, camera + 12, camera + 8, 0.1f))
        return false;
    board->by = (board->by + 1) % static_cast<int>(board->display.cameras.size());
    return true;
}

bool any() { return !s.book.empty(); }

#endif // !DEDICATED

} // namespace cameras
} // namespace hfe
} // namespace dice

// [CHOSEN, not recovered] See ModernMenuRadio.h and docs/orders.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuRadio.h"
#include "ModernMenuCommanding.h"
#include "ModernMenuOrdering.h"
#include "ModernMenuSquads.h"

#include "../BF2HudManager.h"
#include "../HudQuestionManager.h"
#include "../OwnSpawnPage.h"
#include "../OwnWheel.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Game/Command/AssetEngine.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Game/Common/ClientVoteManager.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/GameLogic.h"
#include "../../Game/GameLogic/VoiceMessages.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GameLogic/SquadManager/SquadOrder.h"
#include "../../Game/GeneralSettings.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Orders/OrderWheel.h"
#include "../../Game/Orders/RadioList.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Squads/SquadEngine.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Scene/Object/ObjectUtil.h"
#include "../../Scene/Object/PlayerManager.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace dice {
namespace hfe {

extern ClassManager*       classManager;
extern IGameLogic*         gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*              squadManager;

namespace modern {
namespace radio {

namespace {

const int    kSquads = 9;
using pages::contents;                          // how long a message stands: what a squad wants of the commander, what he is only told
const char* const kAssets[4] = { "artillery", "drone", "vehicle", "crate" };           // by the number of the request of the game

enum Kind { Question, Request, Advice, Told, Offer, Wanted };

struct State
{
    orders::Radio radio;
    std::map<std::string, std::vector<int>> squads;     // who shares a request, by its key
    double       looked = 0.0;
    unsigned int heard = 0;
    std::map<int, int> progress;                // of the squads, and of the bots beyond a thousand
    std::set<int> landings;                     // that he has been told of
    std::map<int, double> asked;                // the squads that he has just given an order, and when
    std::map<int, std::pair<int, std::string>> jobs;    // what their bots are at
    std::set<int> agreed;
    int          team = 0;
    bool         shown = false, all = false;
    std::vector<std::pair<double, orders::Message>> told;
    orders::AskBook book;                       // what he has asked the commander for

    double       offered[4] = { -1000.0, -1000.0, -1000.0, -1000.0 };        // since when the commander has something for him, by the number of the request
    std::string  offers;                        // who that is

    bool         line = false;
    double       closed = 0.0;
    std::string  typed;                         // UTF-8
    wchar_t      half = 0;                      // of a letter that has two
    int          picked = 0;
    std::vector<orders::Guess>  guesses;
    std::vector<orders::Called> called, places, deeds, means;       // deeds and means: in his language
    std::vector<Vec3> stands;                   // the places
    std::vector<int>  owners;
    std::map<int, double> spotted;              // the enemies that have been told of, and when: numbers of the network, or -1 and less, by their type
    std::vector<Spot> spots;
} s;

double now() { return GetTickCount64() * 0.001; }
world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }
ISquadManager* manager() { return static_cast<ISquadManager*>(squadManager); }
float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

// A text of the page with its parts: "\x1fradio.wants\x1fReactors". A part that begins with @ is a text of the page itself.
std::string says(const std::string& key, const std::vector<std::string>& parts = std::vector<std::string>())
{
    std::string all = "\x1f" + key;
    for (const std::string& part : parts)
        all += "\x1f" + part;
    return all;
}

std::string nameOf(int team, int squad)
{
    ISquadInfo* const info = manager()->getSquadInfo(team, squad);
    return std::to_string(squad) + (info ? " " + info->getSquadName() : std::string());
}

std::string leaderOf(int team, int squad)
{
    world::IPlayer* const leader = world::playerManager->getPlayerFromId(manager()->getSquadLeader(team, squad));
    return leader ? std::string(leader->getName()) : std::string();
}

std::string calledSo(const std::string& squad, const std::string& man) { return man.empty() ? squad : squad + " \xC2\xB7 " + man; }

// The flag that a place is at, or how far away it is from him.
std::string placeOf(const Vec3& at, const modernmenu::MapCard* card, world::IPlayer& player)
{
    const modernmenu::SquadDuty duty = squading::placed(at, player.getIsAlive() ? player.getVehicle() : 0, card);
    return !duty.place.empty() ? duty.place : duty.metres >= 0 ? std::to_string(duty.metres) + " m" : std::string("?");
}

void put(orders::Message& one, const Vec3& at)
{
    one.x = at.x;
    one.y = at.y;
    one.z = at.z;
}

void questions(std::vector<orders::Message>& all, world::IPlayer& player, const modernmenu::MapCard* card)
{
    hud::HudQuestionManager* const asks = hudManager->getQuestionManager();
    static const double kWhole[7] = { 20.0, 20.0, 30.0, 20.0, 0.0, 15.0, 0.0 };
    for (int category = 0; asks && category < 7; ++category)
        for (const hud::HudQuestion* const question : asks->questions(category))
        {
            if (!question)
                continue;
            orders::Message one;
            one.key = "question " + std::to_string(category) + " " + std::to_string(question->id);
            one.kind = Question;
            one.number = category;
            one.other = question->id;
            one.answers = true;
            one.tone = "ask";
            one.icon = "follow";
            if (kWhole[category] > 0.0 && question->remainingTime > 0.0)
            {
                one.left = question->remainingTime;
                one.whole = kWhole[category];
            }
            world::IPlayer* const who = category == 0 || category == 5 ? world::playerManager->getPlayerFromId(question->id) : 0;
            if ((category == 0 || category == 5) && !who)
                continue;
            switch (category)
            {
            case 0:
                one.who = who->getName();
                one.asks = says("radio.wantsIn");
                break;
            case 1:
                one.who = calledSo(nameOf(player.getTeam(), question->id), leaderOf(player.getTeam(), question->id));
                one.asks = says("radio.invites");
                break;
            case 2:
            {
                ISquadInfo* const own = manager()->getSquadInfo(player.getTeam(), player.getSquadId());
                const modernmenu::SquadDuty duty = own ? squading::duty(own->getCommanderOrders(), player.getIsAlive() ? player.getVehicle() : 0, card) : modernmenu::SquadDuty();
                world::IPlayer* const chief = world::playerManager->getPlayerFromId(manager()->getCommander(player.getTeam()));
                one.who = says(chief ? "radio.commanderOf" : "radio.commander", { chief ? std::string(chief->getName()) : std::string() });
                one.asks = duty.kind ? says("radio.order", { "@squad.order." + std::to_string(duty.kind), !duty.place.empty() ? duty.place : std::to_string((std::max)(0, duty.metres)) + " m" })
                                     : says("radio.newOrder");
                one.icon = duty.kind == 5 || duty.kind == 10 ? "attack" : duty.kind == 6 ? "cover" : duty.kind == 7 ? "repair" : duty.kind == 8 ? "destroy" : "go";
                break;
            }
            case 3:
                one.who = says("radio.commander");
                one.asks = says("radio.post");
                break;
            case 4:
                one.who = nameOf(player.getTeam(), player.getSquadId());
                one.asks = says("radio.lead");
                break;
            case 5:
                one.tone = "danger";
                one.icon = "destroy";
                one.who = who->getName();
                one.says = says("radio.killedYou");
                one.yes = says("radio.forgive");
                one.no = says("radio.punish");
                break;
            case 6:
            {
                GeneralSettings* const wishes = static_cast<GeneralSettings*>(classManager->getSingleton(std::string("GeneralSettings")));
                ClientVoteManager* const vote = ClientVoteManager::getInstance();
                if ((wishes && wishes->getOutOfVoting()) || !vote || question->id < 1 || question->id > 3)
                    continue;
                one.who = says("radio.vote", { vote->getVoteIssuerName() });
                one.asks = question->id == 1 ? says("radio.voteMap") : says(question->id == 2 ? "radio.voteKick" : "radio.voteChief", { vote->getVoteTargetName() });
                one.yes = says("radio.for");
                one.no = says("radio.against");
                break;
            }
            }
            all.push_back(one);
        }
}

// What the squads want of him who commands: one message for all that want one thing at one place.
std::string assetCalled(const std::string& what);

void requests(std::vector<orders::Message>& all, world::IPlayer& player, const modernmenu::MapCard* card)
{
    s.squads.clear();
    if (!player.getIsCommander())
        return;
    const int team = player.getTeam();
    const std::size_t first = all.size();
    for (int squad = 1; squad <= kSquads; ++squad)
    {
        ISquadInfo* const info = manager()->getSquadInfo(team, squad);
        for (int type = 0; info && type < 4; ++type)
        {
            const SquadOrder* const order = info->getIsAccepted(static_cast<SquadOrderType>(type), static_cast<OrderType>(2)) ? info->getRequest(static_cast<SquadOrderType>(type)) : 0;
            if (!order)
                continue;
            const Vec3 at = order->points[0];
            orders::Message* same = 0;
            for (std::size_t i = first; i < all.size() && !same; ++i)
                if (all[i].number == type && flat(at, Vec3{ all[i].x, all[i].y, all[i].z }) < contents().number("radio.sameWithin"))
                    same = &all[i];
            if (same)
            {
                s.squads[same->key].push_back(squad);
                continue;
            }
            orders::Message one;
            one.key = "request " + std::to_string(squad) + " " + std::to_string(type);
            one.kind = Request;
            one.number = type;
            one.other = squad;
            one.answers = true;
            one.lasts = contents().number("radio.wantsSeconds");
            one.tone = "ask";
            one.icon = kAssets[type];
            one.who = nameOf(team, squad);
            one.asks = says(std::string("radio.wants.") + kAssets[type], { placeOf(at, card, player) });
            one.yes = says(type == 0 ? "radio.fire" : "radio.send");
            put(one, at);
            s.squads[one.key].push_back(squad);
            all.push_back(one);
        }
    }
    for (const command::WantState& want : command::state().wants)      // what the game itself has no request for: docs/squads.md
    {
        const std::string name = assetCalled(want.what);
        if (name.empty() || !manager()->getSquadInfo(team, want.squad))
            continue;
        const Vec3 at = { static_cast<float>(want.x), 0.0f, static_cast<float>(want.z) };
        orders::Message one;
        one.key = "want " + std::to_string(want.squad) + " " + want.what;
        one.kind = Wanted;
        one.other = want.squad;
        one.answers = true;
        one.lasts = contents().number("radio.wantsSeconds");
        one.tone = "ask";
        one.icon = want.what == command::assetName(command::AssetScan) ? "scan" : "artillery";
        for (const command::AssetSheet& sheet : command::sheets())
            if (sheet.id == want.what)
                one.icon = commanding::kindCalled(sheet.kind);
        one.who = calledSo(nameOf(team, want.squad), leaderOf(team, want.squad));
        one.asks = want.placed ? says("radio.wants.own", { name, placeOf(at, card, player) }) : says("radio.wants.now", { name });
        one.yes = says("radio.send");
        if (want.placed)
            put(one, at);
        all.push_back(one);
    }
    for (std::size_t i = first; i < all.size(); ++i)
    {
        if (all[i].kind == Wanted)
            continue;
        const std::vector<int>& squads = s.squads[all[i].key];
        if (squads.size() == 1)
            all[i].who = calledSo(all[i].who, leaderOf(team, all[i].other));
        std::string some;
        for (std::size_t k = 0; k + 1 < squads.size(); ++k)
            some += (some.empty() ? "" : ", ") + nameOf(team, squads[k]);
        if (squads.size() > 1)
            all[i].who = says("radio.and", { some, nameOf(team, squads.back()) });
    }
}

void tell(const std::string& key, const std::string& icon, const std::string& tone, const std::string& who, const std::string& what);
std::string assetCalled(const std::string& what);

// Who commands his side, as the lines of the radio begin.
std::string chiefCalled(const world::IPlayer& player)
{
    world::IPlayer* const chief = manager() ? world::playerManager->getPlayerFromId(manager()->getCommander(player.getTeam())) : 0;
    return chief ? says("radio.chief", { chief->getName() }) : says("radio.commander");
}

bool ofGame(const std::string& what)
{
    for (int asset = 0; asset < command::kAssets; ++asset)
        if (what == command::assetName(asset))
            return true;
    return false;
}

// What the commander says to one of the requests of a leader.
void answers(const std::string& what, const std::string& why, const world::IPlayer& player)
{
    const std::string name = assetCalled(what);
    if (name.empty())
        return;
    const orders::AskTold before = s.book.of(what, now());
    s.book.answers(what, why, now());
    const orders::AskTold told = s.book.of(what, now());
    if (told.stand == before.stand && told.since > 0.01)
        return;                                 // he has heard that already
    if (told.stand == before.stand && told.why == before.why && before.since < 5.0)
        return;
    const std::string because = orders::whyText(what, told.why), key = ofGame(what) ? what : std::string("own");
    if (told.stand == orders::AskRefused)
        tell("refused " + what, "destroy", "danger", chiefCalled(player), key == "own" ? because.empty() ? says("radio.no.own", { name }) : says("radio.becauseOwn", { name, "@" + because })
             : because.empty() ? says("radio.no." + key) : says("radio.because", { "@radio.no." + key, "@" + because }));
    else if (told.stand == orders::AskPromised)
        tell("refused " + what, "hold", "good", chiefCalled(player), says("radio.soon", { name }));
    else if (told.stand == orders::AskComes)
        tell("refused " + what, "hold", "good", chiefCalled(player), what == command::assetName(command::AssetScan) ? says("radio.go.scan") : told.place.empty() ? says("radio.goes", { name })
             : key == "own" ? says("radio.go.own", { name, told.place }) : says("radio.go." + key, { told.place }));
}

// What the commander has said that he has ready: a leader needs one key to have it where he looks to.
const char* const kOffers[4] = { "COMMSL_COMRADIO_artilleryavailable", "COMMSL_COMRADIO_uavavailable", "COMMSL_COMRADIO_vehicledropavailable", "COMMSL_COMRADIO_supplydropavailable" };

void hears(int message, int sender)
{
    world::IPlayer* const player = self();
    world::IPlayer* const chief = world::playerManager->getPlayerFromId(sender);
    if (!player || !chief || chief == player || !player->getIsSquadLeader() || chief->getTeam() != player->getTeam())
        return;
    VoiceMessages* const messages = static_cast<GameLogic*>(gameLogic)->getVoiceMessages();
    for (int i = 0; messages && i < 4; ++i)
    {
        int id = -1, voice = -1, filter = -1;
        if (messages->namesToIds(&id, &voice, &filter, kOffers[i], "commander", "commander") && id == message)
        {
            s.offered[i] = now();
            s.offers = chief->getName();
        }
        // The answer of a commander who is a player, whatever game he plays. Of a bot our server says it in words, and why: his voice comes with that.
        static const char* const kWords[4] = { "artillery", "uav", "vehicledrop", "supply" };
        const bool inWords = command::state().speaks && chief->getIsAIPlayer();
        for (const char* const said : { "_accept", "_deny", "_unavailable" })
            if (!inWords && chief->getIsCommander() && messages->namesToIds(&id, &voice, &filter, std::string(kWords[i]) + said, "commander", "commander") && id == message)
                answers(kAssets[i], said[1] == 'a' ? "comes" : said[1] == 'd' ? "" : "other", *player);
    }
}

void offers(std::vector<orders::Message>& all, world::IPlayer& player)
{
    const double lasts = contents().number("radio.offerSeconds");
    for (int i = 0; i < 4; ++i)
    {
        const double left = lasts - (now() - s.offered[i]);
        if (left <= 0.0 || left > lasts || !player.getIsSquadLeader() || !player.getIsAlive() || player.getIsCommander())
            continue;
        orders::Message one;
        one.key = "offer " + std::to_string(i);
        one.kind = Offer;
        one.number = i;
        one.answers = true;
        one.tone = "ask";
        one.icon = kAssets[i];
        one.left = left;
        one.whole = lasts;
        one.who = s.offers;
        one.asks = says(std::string("radio.offers.") + kAssets[i]);
        one.yes = says("radio.there");
        all.push_back(one);
    }
}

void advice(std::vector<orders::Message>& all, world::IPlayer& player, const modernmenu::MapCard* card)
{
    for (const command::AdviceState& told : command::state().advice)
    {
        orders::Message one;
        one.key = "advice " + std::to_string(told.number);
        one.kind = Advice;
        one.number = told.number;
        one.other = told.squad;
        one.answers = true;
        one.tone = "advice";
        one.icon = told.job == command::JobTake ? "attack" : told.job == command::JobHold ? "cover" : told.job == command::JobDestroy ? "destroy" : told.job == command::JobRepair ? "repair" : "go";
        one.left = command::secondsLeft(told.left);
        one.whole = 40.0;
        one.who = says("radio.advice");
        one.asks = says(std::string("radio.advice.") + command::jobName(told.job), { nameOf(player.getTeam(), told.squad), ordering::placeCalled(told.target, card) });
        if (!told.why.empty())
            one.says = says("radio.because." + told.why, { ordering::placeCalled(told.target, card) });
        all.push_back(one);
    }
}

void tell(const std::string& key, const std::string& icon, const std::string& tone, const std::string& who, const std::string& what)
{
    orders::Message one;
    one.key = key;
    one.icon = icon;
    one.tone = tone;
    one.who = who;
    one.says = what;
    one.lasts = contents().number("radio.toldSeconds");
    s.radio.hears(one, now());
    s.told.push_back(std::make_pair(now(), one));
    if (s.told.size() > 40)
        s.told.erase(s.told.begin());
    spawning::told(who, what, tone == "danger" ? 2 : 1);        // the pages cover the list of the match
}

std::string takes(int order, const std::string& place) { return says("radio.told.taken", { "@squad.order." + std::to_string(order), place }); }

// Of a squad of bots: they answer nobody, and what they are at tells whether they have taken it.
void taken(world::IPlayer& player, const command::SquadState& one, const modernmenu::MapCard* card)
{
    const std::pair<int, std::string> job(one.job, one.target);
    const auto was = s.jobs.find(one.squad);
    const auto asked = s.asked.find(one.squad);
    const bool other = was == s.jobs.end() || was->second != job;
    s.jobs[one.squad] = job;
    if (asked == s.asked.end() || one.job == command::JobNone || one.progress > command::ProgressEngaged || (!other && now() - asked->second < 2.0))
        return;
    s.asked.erase(asked);
    const int order = one.job == command::JobTake ? 5 : one.job == command::JobHold ? 6 : one.job == command::JobRepair ? 7 : one.job == command::JobDestroy ? 8 : 4;
    tell("squad " + std::to_string(one.squad), "hold", "good", nameOf(player.getTeam(), one.squad), takes(order, ordering::placeCalled(one.target, card)));
}

// What was refused to him, or promised, as the page of the squad calls it; empty: not an asset.
std::string assetCalled(const std::string& what)
{
    for (int asset = 0; asset < command::kAssets; ++asset)
        if (what == command::assetName(asset))
            return "@order." + what;
    for (const command::AssetSheet& sheet : command::sheets())
        if (!what.empty() && sheet.id == what)
            return "@" + sheet.name;
    return std::string();
}

std::string whyNot(const std::string& why)
{
    static const std::set<std::string> kSaid = { "allies", "base", "busy", "cooldown", "destroyed", "empty", "enemies", "few", "flag", "nobody", "none", "object", "off", "place", "range",
                                                 "rank", "rate", "sky", "soon", "there" };
    return says("radio.why." + (kSaid.count(why) ? why : std::string("other")));
}

// What has come in since the last time: what was refused to him, and what became of an order.
void reports(world::IPlayer& player, const modernmenu::MapCard* card)
{
    if (s.heard == command::stateNumber())
        return;
    const bool first = s.heard == 0 || s.team != player.getTeam();
    s.heard = command::stateNumber();
    const command::State& told = command::state();
    for (const command::Refusal& one : told.refusals)
    {
        if (!player.getIsCommander() && !assetCalled(one.what).empty())
            answers(one.what, one.why, player);     // to what he has asked his commander for
        else if (one.why != "soon" && one.why != "comes")
            tell("refused", "destroy", "danger", says("radio.refused"), whyNot(one.why));
    }
    std::set<int> landings;
    for (const command::LandingState& one : told.landings)          // for his squad, or for everybody; whoever has opened it knows
        if (landings.insert(one.group).second && !first && !s.landings.count(one.group) && !player.getIsCommander())
            tell("landing " + std::to_string(one.group), "land", "good", says("order.land"), says("radio.landing", { std::to_string(one.places) }));
    s.landings.swap(landings);
    std::map<int, int> before;
    before.swap(s.progress);
    const auto turned = [&](int number, int progress) {
        const auto was = before.find(number);
        s.progress[number] = progress;
        return !first && was != before.end() && was->second != progress;
    };
    if (player.getIsCommander() && !first)
        for (const command::SquadState& one : told.squads)
            taken(player, one, card);
    // By a word of their leader, or because a player leads them now: that is nothing that they have given up.
    const auto over = [](const std::string& why) { return why == "leader" || why == "free"; };
    for (const command::SquadState& one : told.squads)
        if (turned(one.squad, one.progress) && !over(one.why) && player.getIsCommander() && one.job != command::JobNone && one.progress >= command::ProgressDone)
            tell("squad " + std::to_string(one.squad), one.progress == command::ProgressDone ? "hold" : "destroy", one.progress == command::ProgressDone ? "good" : "danger",
                 nameOf(player.getTeam(), one.squad), says(std::string("radio.told.") + command::progressName(one.progress), { ordering::placeCalled(one.target, card) }));
    for (const command::BotState& one : told.bots)
        if (turned(1000 + one.player, one.progress) && !over(one.why) && one.job != command::JobNone && one.progress >= command::ProgressAbandoned)
            if (world::IPlayer* const man = world::playerManager->getPlayerFromId(one.player))
                tell("bot " + std::to_string(one.player), "destroy", "danger", man->getName(), says(std::string("radio.told.") + command::progressName(one.progress), { std::string() }));
}

}

static std::shared_ptr<const modernmenu::MapCard> s_card;       // of the level, for the names of its places

// Into the list of the pages, and nowhere else.
static void notes(const std::string& who, const std::string& what)
{
    orders::Message one;
    one.who = who;
    one.says = what;
    s.told.push_back(std::make_pair(now(), one));
    if (s.told.size() > 40)
        s.told.erase(s.told.begin());
}

void asked(const std::string& what, const Vec3& at)
{
    const std::string name = assetCalled(what);
    if (name.empty())
        return;
    const bool scans = what == command::assetName(command::AssetScan);
    const std::string place = scans ? std::string() : squading::placed(at, 0, s_card.get()).place;
    s.book.asks(what, place, at.x, at.z, now());
    notes(says("radio.you"), ofGame(what) ? place.empty() ? says("radio.asks." + what) : says("radio.askedFor", { "@radio.asks." + what, place })
          : place.empty() ? says("radio.asks.own", { name }) : says("radio.askedForOwn", { name, place }));
}

void stands(const std::string& what, bool there, bool used)
{
    if (there)
        s.book.stays(what);
    else
        s.book.gone(what, used, now());
}

std::map<std::string, orders::AskTold> asks() { return s.book.all(now()); }

void overheard(world::IPlayer& player, const std::string& text)
{
    world::IPlayer* const own = self();
    if (!own || &player == own || player.getTeam() != own->getTeam() || !own->getSquadId() || (player.getSquadId() != own->getSquadId() && !player.getIsCommander()))
        return;                                 // of his squad, and of who commands: the others have their own
    const std::string name = player.getName();
    const std::size_t from = text.compare(0, name.size(), name) == 0 ? text.find_first_not_of(" :", name.size()) : 0;
    if (from != std::string::npos && from < text.size())
        notes(player.getIsCommander() ? says("radio.chief", { name }) : name, text.substr(from));
}

void sent(int squad)
{
    s.asked[squad] = now();
    s.agreed.erase(squad);
}

bool agreed(int squad) { return s.agreed.count(squad) != 0; }

void answered(int squad, bool yes)
{
    world::IPlayer* const player = self();
    ISquadInfo* const info = player && manager() && squad > 0 ? manager()->getSquadInfo(player->getTeam(), squad) : 0;
    if (!info)
        return;
    if (yes)
        s.agreed.insert(squad);
    s.asked.erase(squad);
    const modernmenu::SquadDuty duty = squading::duty(info->getCommanderOrders() ? info->getCommanderOrders() : info->getSquadOrders(), 0, s_card.get());
    tell("squad " + std::to_string(squad), yes ? "hold" : "destroy", yes ? "good" : "danger", calledSo(nameOf(player->getTeam(), squad), leaderOf(player->getTeam(), squad)),
         yes && duty.kind ? takes(duty.kind, duty.place) : says(yes ? "radio.told.yes" : "radio.told.no"));
}

namespace {

bool wanted()
{
    static const int s_setting = graphics::settingNamed("field.radio");
    return functions::on(functions::HudRadioList) && graphics::value(s_setting) != "never";
}

const std::string& keyFor(const char* setting, const std::string& otherwise)
{
    static std::map<std::string, std::string> s_keys;
    std::string& key = s_keys[setting];
    key = graphics::value(graphics::settingNamed(setting));
    if (key.empty())
        key = otherwise;
    return key;
}

bool answers(bool yes)
{
    if (!s.shown)
        return false;
    const orders::Message* const chosen = s.radio.chosen();
    if (!chosen)
        return false;
    if (!s.radio.ready(now()))
        return true;
    const orders::Message one = *chosen;
    s.radio.answered(now());
    if (one.kind == Question)
    {
        hud::HudQuestionManager* const asks = hudManager->getQuestionManager();
        for (hud::HudQuestion* const question : asks ? asks->questions(one.number) : std::vector<hud::HudQuestion*>())
            if (question && question->id == one.other)
            {
                asks->replyQuestion(question, yes, false, true);
                break;
            }
    }
    if (one.kind == Request)
        hudManager->answerRequest(yes, s.squads[one.key], one.number, Vec3{ one.x, one.y, one.z });
    if (one.kind == Wanted)
        commanding::answer(one.key.substr(5), yes);            // "want 3 scan": as his page calls it
    if (one.kind == Offer)
    {
        static const orders::Means kAsks[4] = { orders::Artillery, orders::Drone, orders::Vehicle, orders::Crate };
        s.offered[one.number] = -1000.0;
        if (yes)
            ordering::asks(kAsks[one.number]);
    }
    if (one.kind == Advice)
    {
        command::Order order;
        order.kind = command::OrderAdvice;
        order.number = one.number;
        order.yes = yes;
        command::send(order);
    }
    return true;
}

// Below one of our pages as well: there it is in a bar of its own, and in the list once the page has gone.
// Also while it cannot be seen, before he has come in: a question that comes then waits here for him, and the words of the original would stand beside it.
bool lists() { return s.shown || (self() && wanted()); }

// ---- the line

orders::Chair chair()
{
    world::IPlayer* const player = self();
    return !player || !player->getIsAlive() || player->getIsManDown() ? orders::Member : player->getIsCommander() ? orders::Commander
         : player->getIsSquadLeader() && player->getSquadId() ? orders::Leader : orders::Member;
}

void guess()
{
    s.guesses = orders::guesses(s.typed, s.called, s.places, s.deeds, s.means, 4);
    s.picked = 0;
}

void opens(const modernmenu::MapCard* card)
{
    world::IPlayer* const player = self();
    s.line = true;
    s.typed.clear();
    s.half = 0;
    s.called.clear();
    s.places.clear();
    s.stands.clear();
    s.owners.clear();
    if (chair() == orders::Commander)
    {
        for (int squad = 1; squad <= kSquads; ++squad)
            if (ISquadInfo* const info = world::playerManager->getNrOfPlayersInSquad(player->getTeam(), squad) > 0 ? manager()->getSquadInfo(player->getTeam(), squad) : 0)
                s.called.push_back(orders::Called{ info->getSquadName(), squad });
    }
    else
    {
        const std::list<world::IPlayer*>& members = world::playerManager->getPlayersInSquad(player->getTeam(), player->getSquadId());
        for (world::IPlayer* const one : std::vector<world::IPlayer*>(members.begin(), members.end()))
            if (one && one != player && one->getIsAIPlayer())
                s.called.push_back(orders::Called{ one->getName(), one->getId() });
    }
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    for (const auto& one : points ? *points : std::map<unsigned int, world::IObject*>())
    {
        world::IControlPoint* const point = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : 0;
        std::string name;
        if (point && card)
            for (const modernmenu::CardFlag& flag : card->flags)
                if (flag.told.id == static_cast<int>(one.first))
                    name = flag.name;
        if (name.empty())
            continue;
        s.places.push_back(orders::Called{ name, static_cast<int>(one.first) });
        s.stands.push_back(one.second->getAbsolutePosition());
        s.owners.push_back(point->getTeam());
    }
    guess();
}

void gives()
{
    world::IPlayer* const player = self();
    if (!player || s.picked < 0 || s.picked >= static_cast<int>(s.guesses.size()) || chair() == orders::Member)
        return;
    const orders::Guess& one = s.guesses[s.picked];
    orders::Aim aim;
    if (one.place >= 0)
    {
        aim.kind = orders::Aim::Flag;
        aim.side = !s.owners[one.place] ? 0 : s.owners[one.place] == player->getTeam() ? 1 : 2;
        aim.x = s.stands[one.place].x;
        aim.y = s.stands[one.place].y;
        aim.z = s.stands[one.place].z;
    }
    ordering::gives(aim, one.deed < 0 ? -1 : s.deeds[one.deed].id, one.means < 0 ? -1 : s.means[one.means].id, one.squad < 0 ? -1 : s.called[one.squad].id);
}

} // anonymous namespace

void begins()
{
    hud::OwnWheel& hook = hud::ownWheel();
    hook.answers = &answers;
    hook.lists = &lists;
    hook.hears = &hears;
    hook.writes = &writes;
}

const std::vector<Spot>& spots()
{
    s.spots.erase(std::remove_if(s.spots.begin(), s.spots.end(), [](const Spot& one) { return since(one.at) > 2.7; }), s.spots.end());
    return s.spots;
}

double since(double at) { const double gone = now() - at; return gone < 0.0 ? 1.0e6 : gone; }

double timeLeft()
{
    const double left = gameLogic && gameLogic->getGameStatus() == 1 ? gameLogic->getTimeToNextStateChange() : 0.0;
    return left > 0.0 && left < 86400.0 ? left : 0.0;
}

// A limit that the match has says so when little of it is left: "clock.told" of contents.con, in seconds.
static void tellTime()
{
    static double s_before = 0.0;
    const double left = timeLeft(), before = s_before;
    s_before = left;
    if (left <= 0.0 || before <= left || before - left > 3.0)
        return;
    for (const std::string& one : contents().list("clock.told"))
    {
        const int at = std::atoi(one.c_str());
        if (at <= 0 || before <= at || left > at)
            continue;
        const bool minutes = at >= 60 && at % 60 == 0;
        tell("clock", "go", at <= 60 ? "danger" : "told", std::string(), says(minutes ? at == 60 ? "clock.minute" : "clock.minutes" : "clock.seconds", { std::to_string(minutes ? at / 60 : at) }));
    }
}

void spotted(int spotter, int target, int type, const Vec2& at)
{
    world::IPlayer* const own = self();
    if (!own || !io::networkManager)
        return;
    // Every map of the HUD hears of it, and a bot says it again as long as he sees him.
    const double time = now();
    double& last = s.spotted[target ? target : -(1 + type)];
    if (time - last < 6.0 && time >= last)
        return;
    last = time;
    world::IObject* const seen = target ? io::networkManager->getObject(static_cast<unsigned short>(target)) : 0;
    world::IObject* const root = seen ? world::getRootParent(seen) : 0;
    const Vec3 where = root ? root->getAbsolutePosition() : Vec3{ at.x, 0.0f, at.y };
    static int s_number = 0;
    s.spots.push_back({ ++s_number, where.x, where.z, time });
    // What it is: by what stands there, else by what he has said.
    static const std::pair<int, const char*> kSaid[] = { { 0, "tank" }, { 3, "apc" }, { 1, "jeep" }, { 20, "aa" }, { 23, "heli" }, { 5, "jet" }, { 21, "boat" } };
    static const char* const kRides[] = { "tank", "apc", "heli", "jeep", "jet", "aa", "boat" };        // VehicleHudCompTemplate::getVehicleType
    std::string kind = "man";
    if (world::IObjectTemplate* const made = root ? const_cast<world::IObjectTemplate*>(root->getTemplate()) : 0)
    {
        world::VehicleHudCompTemplate* const hud = made->getClassID() != world::CID_SoldierTemplate
                                                       ? static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
        if (hud && hud->getVehicleType() >= 0 && hud->getVehicleType() < 7)
            kind = kRides[hud->getVehicleType()];
    }
    else
        for (const std::pair<int, const char*>& one : kSaid)
            if (one.first == type)
                kind = one.second;
    world::IObject* const body = spotter ? io::networkManager->getObject(static_cast<unsigned short>(spotter)) : 0;
    std::string who;
    for (world::IPlayer* const player : world::playerManager->getPlayers(own->getTeam()))
        if (body && player && player->getDefaultVehicle() == body)
            who = player->getName();
    const modernmenu::SquadDuty near_ = squading::placed(where, 0, s_card.get());
    const std::string what = "@radio.spot." + kind;
    spawning::told(who, near_.place.empty() ? says("radio.spot", { what }) : says("radio.spotAt", { what, near_.place }), 2);
}

void frame(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help&)
{
    if (s_card != card)                         // another level: nothing is left of what he wanted there
        s.book.clear();
    s_card = card;
    tellTime();
    world::IPlayer* const player = self();
    s.shown = player && hudManager && gameLogic && manager() && wanted() && squading::watches() && spawning::interfaceDrawn();
    if (s.line && (!s.shown || chair() == orders::Member))
        closes();
    if (!player || !hudManager || !manager() || !gameLogic)
    {
        s = State();
        return;
    }
    if (now() - s.looked < 0.1)
        return;
    s.looked = now();
    static const int s_level = graphics::settingNamed("field.level"), s_setting = graphics::settingNamed("field.radio");
    const std::string wish = graphics::value(s_setting);
    s.all = wish == "always" || (wish == "usual" && graphics::value(s_level) == "full");
    if (s.team != player->getTeam())
    {
        s.radio.clear();
        s.progress.clear();
        s.told.clear();
        s.book.clear();
    }
    reports(*player, card.get());
    s.team = player->getTeam();
    std::vector<orders::Message> all;
    questions(all, *player, card.get());
    requests(all, *player, card.get());
    offers(all, *player);
    advice(all, *player, card.get());
    s.radio.stands(all, now());
    if (s.line && s.places.empty())
        opens(card.get());
}

bool key(const std::string& name)
{
    if (!s.shown || name.empty() || s.line)
        return false;
    if (s.radio.chosen())
    {
        if (name == keyFor("radio.yes", "Y"))
            return answers(true);
        if (name == keyFor("radio.no", "U"))
            return answers(false);
        if (name == keyFor("radio.next", "I"))
        {
            s.radio.next(now());
            return true;
        }
    }
    if (name == keyFor("radio.line", "O") && functions::on(functions::HudOrderLine) && chair() != orders::Member && !ordering::open())
    {
        opens(0);
        s.places.clear();                       // the next picture has the card, and the names on it
        return true;
    }
    return false;
}

bool offered() { return s.line || (wanted() && squading::watches()); }

// Also for a moment after it: the key that closed it is still down, and the game would open its menu.
bool writes() { return s.line || now() - s.closed < 0.25; }

void closes()
{
    if (s.line)
        s.closed = now();
    s.line = false;
}

void typed(int key)
{
    if (!s.line)
        return;
    switch (key)
    {
    case VK_ESCAPE:
        closes();
        break;
    case VK_RETURN:
        gives();
        closes();
        break;
    case VK_BACK:
        while (!s.typed.empty() && (static_cast<unsigned char>(s.typed.back()) & 0xC0) == 0x80)
            s.typed.pop_back();
        if (!s.typed.empty())
            s.typed.pop_back();
        else
            closes();
        guess();
        break;
    case VK_UP:
        s.picked = (std::max)(0, s.picked - 1);
        break;
    case VK_DOWN:
        s.picked = (std::min)(static_cast<int>(s.guesses.size()) - 1, s.picked + 1);
        break;
    }
}

void character(wchar_t letter)
{
    if (!s.line || letter < 32 || letter == 127 || s.typed.size() > 40)
        return;
    wchar_t wide[2] = { letter, 0 };
    int count = 1;
    if (letter >= 0xD800 && letter < 0xDC00)
    {
        s.half = letter;
        return;
    }
    if (letter >= 0xDC00 && letter < 0xE000)
    {
        wide[0] = s.half;
        wide[1] = letter;
        count = 2;
    }
    char narrow[8] = {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, wide, count, narrow, sizeof narrow, 0, 0);
    s.typed.append(narrow, (std::max)(0, length));
    guess();
}

void words(const std::vector<std::string>& deeds, const std::vector<std::string>& means)
{
    s.deeds.clear();
    s.means.clear();
    for (std::size_t i = 0; i < deeds.size(); ++i)
        s.deeds.push_back(orders::Called{ deeds[i], static_cast<int>(i) });
    for (std::size_t i = 0; i < means.size(); ++i)
        s.means.push_back(orders::Called{ means[i], static_cast<int>(i) });
}

std::vector<modernmenu::FieldMessage> log()
{
    std::vector<modernmenu::FieldMessage> all;
    for (const std::pair<double, orders::Message>& one : s.told)
    {
        modernmenu::FieldMessage message;
        message.tone = one.second.tone;
        message.who = one.second.who;
        message.says = one.second.says;
        message.seconds = static_cast<int>(now() - one.first);
        all.push_back(message);
    }
    return all;
}

modernmenu::FieldRadio shown()
{
    modernmenu::FieldRadio now_;
    now_.shown = s.shown;
    if (!s.shown)
        return now_;
    now_.all = s.all;
    now_.yes = keyFor("radio.yes", "Y");
    now_.no = keyFor("radio.no", "U");
    now_.next = keyFor("radio.next", "I");
    for (const orders::Radio::Shown& one : s.radio.shown(s.all ? 5 : 1, now(), now_.more))
    {
        modernmenu::FieldMessage message;
        message.icon = one.message->icon;
        message.tone = one.message->tone;
        message.who = one.message->who;
        message.says = one.message->says;
        message.asks = one.message->asks;
        message.yes = one.message->yes;
        message.no = one.message->no;
        message.seconds = static_cast<int>(one.age);
        message.part = one.part;
        message.chosen = one.chosen;
        now_.messages.push_back(message);
    }
    now_.commander = chair() == orders::Commander;
    now_.line = s.line;
    if (!s.line)
        return now_;
    now_.typed = s.typed;
    now_.picked = s.picked;
    static const int kTimers[orders::kMeans] = { command::AssetArtillery, command::AssetDrone, command::AssetCrate, command::AssetVehicle };
    for (const orders::Guess& guess : s.guesses)
    {
        modernmenu::FieldGuess one;
        one.deed = guess.deed < 0 ? -1 : s.deeds[guess.deed].id;
        one.means = guess.means < 0 ? -1 : s.means[guess.means].id;
        one.squad = guess.squad < 0 ? std::string() : s.called[guess.squad].name;
        one.place = guess.place < 0 ? std::string() : s.places[guess.place].name;
        if (one.means >= 0)
            for (const command::TimerState& timer : command::state().timers)
                if (timer.asset == kTimers[one.means])
                    one.left = command::secondsLeft(timer.left);
        now_.guesses.push_back(one);
    }
    return now_;
}

} // namespace radio
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32

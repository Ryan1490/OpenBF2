// [CHOSEN, not recovered] docs/modern-menu.md. What the main menu, the pause menu, the loading page and the end of a round
// ask of the game. Like ModernMenuUi.h it is read by both sides, so no engine types here.
#ifndef MENU_MODERN_GAME_H
#define MENU_MODERN_GAME_H

#include "ModernMenuCards.h"
#include "../../Game/Orders/BattlePlan.h"
#include "../../Game/Pages/PageContents.h"
#include "ModernMenuSetup.h"
#include "../../Game/Arsenal/WeaponFacts.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace modernmenu {

struct ProfileRow
{
    int         index = 0;
    std::string name;
    bool        online = false;             // logs in to an account, with a password
    bool        remembered = false;         // which the profile holds; it never reaches the pages
    bool        last = false;               // played the last time
};

// A map in one mode. `picture` is "game:<file>".
struct MapChoice
{
    std::string      path, name, mode, description, picture;
    std::vector<int> sizes;                 // players, smallest first; of kCoop those that bots can play
    bool             solo = false;          // a layout for one player and his bots: sp1 to sp3, or kCoop where the level has none of them
};

struct ServerRow
{
    std::string name, map, mode, mod, address;
    int         players = 0, places = 0, ping = 0;
    int         queryPort = 0, hostPort = 0;
    bool        locked = false, favourite = false;
    bool        playable = true;            // this version and the running mod
};

struct Loading
{
    std::string level;                      // its folder; empty: not one of this mod
    std::string map, mode, description, welcome;
    std::vector<std::string> pictures;      // of the level, shown one after the other
    std::shared_ptr<const MapCard> card;
    int         ticketRatio = 100;          // of a server elsewhere
    std::string goal;                       // how this layout is won, in the game's own words
    std::string team[2];                    // short names, "US"; empty until the level has told them
    int         size = 0;                   // players that the layout is made for
    double      progress = 0.0;             // 0 to 1
    double      secondsLeft = -1.0;         // negative: not known
    std::string phase;                      // LoadTime.log's name of what is loaded now
    std::string item;                       // the file, by its name alone
    int         count = 0, usual = 0;       // files of this phase so far, and in the last load of the level
    bool        firstTime = false;          // the level was never loaded here: shaders are compiled
    bool        ready = false;              // the player can enter
    std::string work;                       // what is made only once for this map, "Navmesh", and the part that is done
    double      workPart = 0.0;
    int         picture = 0, pictureOf = 0; // which of the pictures of the level is being taken (Game/MapPictures.h)
    double      minimapPart = -1.0;         // 0 to 1 while its minimap is made
    bool        own = false;                // a match on this computer, set up as `setup`
    GameSetup   setup;
    int         place = 0, places = 0;      // in the list of maps; 0: there is none
    std::string next;                       // the map after this one
};

struct RoundPlayer
{
    std::string name;
    int         score = 0, teamScore = 0, kills = 0, deaths = 0;
    bool        commander = false, local = false;
};

struct Round
{
    std::string level;                      // its folder
    std::string              map, team[2];
    std::string              side[2];       // "US", as on the card; empty when there is none
    int                      winner = 0;    // 0: a draw
    std::vector<RoundPlayer> players[2];
    bool                     over = false;  // the next one has not begun yet
    int                      seconds = 0;   // until it does, when that is known
};

// What he has done in the matches of his own computer: docs/career.md
struct CareerRank
{
    std::string name, picture;              // in the words of the game
    long        points = 0;                 // that it takes
    int         opens = 0;                  // weapons
};

struct CareerNeed
{
    std::string count;                      // the text "count.<this>"
    int         badges = 0;                 // instead of that: this level of the badges of all classes
    bool        time = false, round = false;                // in seconds; in one round
    long        now = 0, least = 0;
    double      part = 0.0;
};

struct CareerLevel                          // of an award; a badge has three
{
    std::string name, picture;
    bool        has = false;
    int         day = 0;                    // since when, 20261223
    std::string place;
    std::vector<CareerNeed> needs;
};

struct CareerAward
{
    int         id = 0, kind = 0;           // 0: a badge, 1: a medal, 2: a ribbon
    int         has = 0;                    // levels
    std::string about;
    std::vector<CareerLevel> levels;
};

struct CareerFit                            // an accessory, or a weapon of his list
{
    std::string name, icon;
    long        least = 0;                  // killed with the weapon until it opens; of the list: that he has killed
};

struct CareerGun
{
    std::string id, name, icon;
    int         level = 0;                  // 0: from the beginning
    long        kills = 0;
    dice::hfe::arsenal::Facts facts;
    std::vector<CareerFit> fits;
};

struct CareerClass
{
    std::string name, icon;
    int         opened = 0;
    std::vector<CareerGun> guns;            // empty: no match of this mod has been played yet
};

struct CareerScreen
{
    bool        there = false;              // a local profile is chosen
    int         rank = 0;
    std::vector<CareerRank> ranks;
    long        points = 0;
    long        roundsLeft = 0;             // until the next rank, as his last ones went; 0: nobody knows
    int         toOpen = 0, opened = 0;     // weapons
    long        teamwork = 0, kills = 0, deaths = 0, rounds = 0, won = 0, best = 0;
    double      hours = 0.0;
    long        ofRound = 0;                // the points of the round that is on, or has just ended
    std::string lastPlace;                  // of the last round that has ended; empty: there is none
    int         lastDay = 0;
    long        lastSeconds = 0, lastPoints = 0;
    std::vector<std::pair<std::string, long>> last;         // what he has done in it: the text "last.<this>", and how often
    std::vector<CareerAward> awards;
    std::vector<std::pair<int, int>> soon;  // places in it, and the level: what he is nearest to
    std::map<std::string, long> counted;    // everything that is counted, by its name
    std::vector<CareerClass> classes;
    std::vector<CareerFit>   weapons;       // the five that he uses most
};

// Every function that can fail returns the name of a text for the player, empty when it went well.
struct SpawnItem
{
    std::string id, name, icon;             // id: the template; icon: an image
    std::string why;                        // the name of the text that says why it cannot be had; empty: it can
    double      weight = 0.0;
    bool        chosen = false;
    bool        opens = false;              // it is locked, and his rank lets him open it now: spawnOpen
};

struct SpawnFit                              // an accessory of the weapon that is chosen for a place
{
    std::string id, name, icon;
    std::string type;                       // "optic": the text "fit.optic", or as it is; of one type he has one
    std::string why;                        // as SpawnItem::why
    bool        opens = false;
    bool        chosen = false;
    bool        colours = false;            // it has no picture of its own, and `icon` is a piece of what it paints the weapon with: the weapon itself shows that
};

struct SpawnSlot
{
    int                    slot = 0;        // ObjectTemplate.itemIndex: the key of its number takes it in the hands
    std::string            kind;            // the name of a text: "slot.3", or "slot." and what the file of the mod says
    std::vector<SpawnItem> items;           // one: there is nothing to choose
    std::vector<SpawnFit>  fits;            // those of one type after each other
    std::string            icon;            // of the weapon with what is on it, where the mod has a picture of that; empty: SpawnItem::icon
};

struct SpawnClass
{
    std::string name, icon;
};

struct CardStand                            // somebody who is on a map, or a vehicle: where it is, asked for with every picture
{
    enum { kNobody = -1, kSelf = -2 };
    int          player = kNobody;
    unsigned int thing = 0;                 // IObject::getObjectId; 0: it is a player
    unsigned int contact = 0;               // one that the server has measured (Menu/MapContacts.h); 0: it is none
    int          zone = 0;                  // a craft of his side that flies about: CardRing::flies
    bool         there = false;
    double       x = 0.0, z = 0.0, turn = 0.0;      // degrees from the top of the map, clockwise
    double       alpha = 1.0;               // how much of his mark is to be seen: that of a drone comes with the beam and fades
};

struct FeedLine                             // on the maps of a match: who has killed whom, or what somebody has said by radio
{
    std::string who, whom, icon, word;      // who: empty, he has done it himself; icon: with what; word: that weapon without a picture, or the whole line of the radio
    int         whoTone = 0, whomTone = 0;  // 1 of his side, 2 of the enemy, 3 himself, 4 of his squad
    bool        radio = false;
};

struct SpawnPlace
{
    int         player = CardStand::kNobody;        // of a squad leader; as in CardPerson
    unsigned int thing = 0;                 // of a vehicle
    int         group = 0;
    std::string name;                       // of the flag, or of the leader of the squad
    std::string what, at;                   // the same without its number: the flag, or the vehicle and the flag that it is at. Several of one kind are one entry of the list
    double      x = 0.0, z = 0.0;           // in the world
    bool        open = true, leader = false;
    int         flag = -1;                  // of MapCard::flags: it is one of its places
    std::string icon;                       // of the vehicle that it is in
    bool        vehicle = false;            // in one; without an icon nobody has told this computer which
    double      wide = 0.0;                 // metres around x and z in which he comes in; 0: nobody knows
    int         room = 0, left = 0;         // out of the sky, where a commander wants them: how many can still come, and for how many seconds; 0: it is no such place
};

struct CardReady                            // at a flag of his side, where the server runs on this computer: what waits there at this moment
{
    int         flag = -1;                  // mapinfo::Flag::id
    std::string name, icon;                 // of CardVehicle
    int         ready = 0;
    double      next = -1.0;                // seconds until another one; negative: none is on its way
};

struct SpawnMate
{
    int         player = 0;
    std::string name, icon;                 // of his class
    bool        alive = false, leader = false;
};

struct ArsenalThing                         // a weapon as he tries it on: Page::Arsenal, docs/arsenal.md
{
    int                      slot = 0;      // SpawnSlot::slot
    std::string              item;          // SpawnItem::id
    std::vector<std::string> with;          // SpawnFit::id
};

struct ArsenalSheet
{
    std::string               name, icon;
    std::vector<SpawnFit>     fits;         // what it can have; `chosen`: it is on it
    dice::hfe::arsenal::Facts facts;        // of it with all that
};

struct ArsenalSpot                          // where a piece of it is on the picture, 0 to 1 across the window
{
    bool   there = false;
    double x = 0.0, y = 0.0;
};

struct SpawnView                            // the thing of his kit that he turns with the mouse
{
    ArsenalThing thing;                     // this one, where it has an item; else what he has in that place
    int   slot = -1;                        // SpawnSlot::slot
    float left = 0.0f, top = 0.0f, width = 1.0f, height = 1.0f;     // where, of the window: 0 to 1
    float aspect = 1.0f;                    // of the window, width by height
    float turn = 0.0f, tilt = 0.0f;         // degrees; 0: its right side
    float larger = 1.0f;                    // 1: as large as there is room
};

struct SpawnSquad                           // of his side, for one who is in none
{
    int         id = 0;                     // 1 to 9
    std::string name;
    int         members = 0;
    bool        open = true;                // false: full
    bool        asks = false;               // locked: its leader is asked
};

struct SpawnLine                            // of the chat
{
    enum From { Match, Side, Enemy, Squad, All = Enemy };      // to whom: Side, Squad or All

    std::string text;                       // with the name of who says it, as the HUD has it
    int         from = Match;
};

struct CardPerson                           // on the map: of the page of his squad, of that where he comes in
{
    // Own: of his squad; Ride: a vehicle with somebody of his side in it; Troop: a squad, where its leader is; Wish: what a squad wants there
    // Duty: at the place that somebody has been sent to, what he does there and who; Fall: what comes out of the sky there; Empty: a vehicle with nobody in it
    // Landmark: what can be destroyed there and is worth it: a bridge, or what the commander of his side needs. tone 3: it is destroyed
    enum Kind { Mate, Hurt, Chosen, Himself, Order, Ally, Own, Ride, Troop, TroopChosen, Wish, Enemy, EnemyRide, Duty, Fall, Empty, Landmark };
    double      x, z;
    std::string label;
    int         kind;
    // What a press on him tells. No id: nothing.
    std::string id, name, state, icon;
    double      health;                     // 0 to 1; below 0: not told
    std::vector<std::pair<std::string, std::string>> facts;     // the name of a text, and what stands beside it
    std::string key;                        // who it is from one look at the match to the next, for it glides between the two; empty: `id`
    int         squad = 0;                  // of his side; 0: in none
    bool        lit = false;                // of a squad that is chosen
    bool        leader = false;             // of his squad: a badge with its number, on foot; aboard, that number stands beside the vehicle
    bool        chief = false;              // the commander of his side: a badge with a star
    std::string word;                    // a word beside the mark: the number of a man of his squad
    int         player = CardStand::kNobody;        // who that is, or which vehicle: then it is followed with every picture (Game::whereNow)
    unsigned int thing = 0;
    unsigned int contact = 0;               // likewise, of CardStand
    double      alpha = 1.0;                // of one that is not followed
    bool        turns = false;              // it is told where he looks, and where a vehicle goes
    int         tone = 0;                   // of a Troop: 3 it has given up what it was told, 4 it has nothing to do
    double      turn = 0.0;                 // as in CardStand
    std::string colour;                     // of his squad, "#5ab4ff"; empty: that of the kind
    int         beside = 0;                 // of a Duty: so many others already hang there
    std::string role;                       // of a man: the picture of his class, as SpawnClass::icon; of a vehicle: "ride" and its type, 0 to 6 (VehicleHudCompTemplate::getVehicleType)
    std::vector<std::string> aboard;        // of a vehicle: the pictures of the classes of those of his side who sit in it
    bool        fixed = false;              // of an empty one: a weapon that stays where it is

    CardPerson(double x = 0.0, double z = 0.0, const std::string& label = std::string(), int kind = Mate) : x(x), z(z), label(label), kind(kind), health(-1.0) {}
};

struct CardRing                             // around a place on the map: what is in the air over it
{
    double x = 0.0, z = 0.0, metres = 0.0;
    // "drone", "jam", "foe" (what jams is about there), "limit", "fire" (where shells fall); "spot" (one of the enemy has just been told of) and "impact" (a shell has come
    // down): for a moment, and as large on every map, whatever `metres` says
    std::string tone, label;
    std::string key;                        // which one it is from one look to the next
    int    seconds = 0;
    std::string what;                       // of one that jams: "map", "lock", "both", "cover", "decoys"; of a drone: "cone", "pulse", "steady", else it goes round
    double turn = 0.0;                      // of a cone: degrees from the top, clockwise
    std::string look, colour;               // of what jams or looks, as its mod has it: ObjectTemplate.asset.look; empty: as the pages do
    int    frames = 1;                      // of a picture
    double rate = 12.0;
    int    zone = 0;                        // whose beam it is: Game::beamAt. 0: none goes round
    int    flies = 0;                       // that craft goes along a way or with a squad: it is followed with every picture (CardStand::zone). 0: it stays there
    int    squad = 0;                       // that it goes along with, or that comes down there
    unsigned int thing = 0;                 // the vehicle that it is around: it goes with that one, picture by picture
    int    room = 0;                        // "land": how many can still come
    std::vector<std::pair<double, double>> way;     // that it flies along: metres, x and z
    std::string end;                        // of that way: "once", "back" or "loop" (Game/Command/Route.h)
};

struct CardWay                              // of a plan of the commander: docs/battle-plan.md
{
    std::vector<std::pair<double, double>> path;         // metres, x and z
    int  step = 0;                          // its colour
    bool faint = false;                     // of a step that is not looked at
    std::string label;
    std::string from;                       // CardPerson::key: a thin line that begins where that one is now, to what he has been told to do; empty: a way of a plan
    std::string colour;                     // of a thin one; empty: that of all of them
    bool lit = false;
    bool air = false, never = false;        // of what flies along one, straight from place to place; never: it does not come so far
    bool marked = false;                    // there is a mark at its end: it needs no head
};

struct CardMark                             // likewise: a place in it
{
    double x = 0.0, z = 0.0, metres = 0.0;  // metres: of the circle around it, 0: none
    std::string icon, label;                // order_<icon>.png; empty: the label alone, a number
    int  step = 0;
    bool faint = false;
    bool air = false;                       // of the way of what flies
};

struct SpawnScreen
{
    std::vector<CardPerson> enemies, falls; // that the map of the game shows him now: who has been seen, and what falls out of the sky for his side
    std::string team[2];                    // "US"
    int         men[2] = { 0, 0 };          // players and bots of each
    int         side = 0;                   // 1 or 2
    bool        sideRefused = false;        // he has asked for the other one just now, and the server has left him where he is
    std::vector<SpawnClass> classes;
    int         chosen = -1;                // of them
    std::vector<SpawnSlot>  slots;
    double      weight = 0.0, maxWeight = 0.0;
    std::vector<SpawnPlace> places;
    int         place = 0;                  // SpawnPlace::group; 0: none
    bool        lost = false;               // he had one, and nobody comes in there any more: he has to choose
    std::string lostName;                   // empty: men were to fall out of the sky there
    std::string squad;                      // its name; empty: in none
    std::vector<SpawnMate>  mates;
    std::vector<SpawnSquad> squads;
    bool        squadless = false;          // he may join one or make one
    bool        mayJoin = true;             // false: he has died once and is not back yet. A rule of the game
    bool        mayCreate = true;           // false: his side has the nine squads that there can be
    bool        leads = false, locked = false;      // his squad; locked: whoever wants to join it asks him
    std::string commander;                  // of his side, when that is somebody else
    bool        canCommand = false, commands = false;
    std::vector<SpawnLine> lines;           // the last ones, the newest at the end
    std::vector<SpawnLine> written;         // likewise, only what somebody has typed
    std::map<int, std::string> roles;       // CardPerson::role of everybody else of his side who lives, on foot or aboard, by his number
    std::string question;                   // an invitation to a squad, a vote...: spawnAnswer
    double      wait = 0.0;                 // seconds until he may
    bool        asked = false;              // he wants to as soon as he may
    bool        alive = false;              // he is in the game and chooses for the next time
    bool        down = false;               // he lies there and can still be helped up
    bool        mayEnd = false;             // he may give this life up: he lives, or lies there
    bool        mayRoam = false;            // he is dead, and the server lets the dead fly about
    bool        mayClose = false;           // there is something behind the page: the match, or where he lies
    bool        alone = false;              // he comes back by himself, without being asked: a setting of his profile
    std::shared_ptr<const MapCard> card;    // with the flags and tickets of now
    std::vector<CardPerson> people;         // of his side
    std::vector<CardRing> air;              // drones, jammers and drops of his side
    bool        jammed = false;             // docs/command-assets.md: the enemy jams the map of whoever stands where he does
    bool        stands = false;             // he is out there, and where: metres
    double      x = 0.0, z = 0.0;
    std::vector<CardReady>  ready;
};

// ---- his squad: Page::Squad, docs/squads.md

struct SquadMan
{
    int         player = -1;
    std::string name, icon, kind;           // his class, as the mod calls it
    std::string weapon, vehicle;            // what he holds, what he is in; empty: not told, on foot
    int         state = 4;                  // dice::hfe::squads::State
    int         asks = 0;                   // while he calls for somebody: 1 a medic, 2 ammunition, 3 a repair
    int         left = -1;                  // seconds that he can still be helped up; -1: he stands, or nobody knows
    double      health = 0.0;               // 0 to 1
    int         metres = -1;                // from the player; -1: one of the two is not in the match
    double      x = 0.0, z = 0.0;
    bool        leader = false, bot = false, talks = false, muted = false;
    bool        calls = false;              // the player leads a squad, and may ask him to come over
    unsigned int ride = 0;                  // IObject::getObjectId of the vehicle that he is in; 0: he is on foot
    std::string job, place, why;            // of a bot: what he is at, "take" of command::jobName, and the flag; why he does not do it
    int         progress = 0, away = 0;     // command::Progress; metres that he still has to go
    bool        told = false;               // that has been said to him alone
};

struct SquadOther
{
    int         id = 0;                     // 0: whoever of his side has no squad
    std::string name;
    std::vector<SquadMan> men;              // its leader first
    bool        open = true, asks = false;  // there is room, or a bot makes some; its leader is asked first
};

struct SquadDuty                            // an order
{
    int         kind = 0;                   // SquadOrder::orderId: 4 to 10; 0: none
    std::string place;                      // the flag that it is at
    double      x = 0.0, z = 0.0;
    int         metres = -1;
    bool        asks = false;               // he may take it or not
    std::string job;                        // of what he has been told alone: "follow" of command::jobName
};

struct SquadAsk                             // what the squad waits for from the commander
{
    std::string name;                       // "artillery", "drone", "crate", "vehicle"
    std::string title;                      // of an asset of the mod: a text; name is its kind then
    double      x = 0.0, z = 0.0;
    int         seconds = 0;                // since it has asked
};

struct SquadMeans;                          // below CommandAsset, which it has a copy of

struct SquadScreen
{
    int  side = 0;                          // 1 or 2
    int         number = 0;
    std::string name, leader;               // leader: when that is somebody else
    bool        squadless = false, leads = false, commands = false, locked = false;
    bool        alive = false;
    bool        flies = false;              // he has come here out of the free camera, and goes back to it
    double      x = 0.0, z = 0.0;           // where he is, or that camera
    SquadMan    self;                       // himself; player -1: nobody
    std::vector<SquadMan>   men;            // beside him: who needs something first
    std::vector<SquadOther> others;
    SquadDuty   fromCommander, fromLeader;
    SquadDuty   mine;                       // what his leader has told him alone
    std::vector<SquadAsk> asks;
    std::vector<SquadMeans> means;          // of a leader; empty: nobody commands, or his side has nothing
    int         ordered = 0;                // seconds since the order of the commander has come
    std::vector<struct FieldMessage> log;   // what he has asked for, been told and heard, the last one at the end
    SquadDuty   mission;                    // what the squad is at when nobody has given it an order: that of the bot who leads it
    bool        speaks = false, idle = false;               // squads::Lead; idle: he may take the lead
    int         untilNamed = 0, untilSpawn = 0;
    bool        views = false;              // who waits may look through a mate
    bool        viewsAlive = false;         // and whoever fights
    bool        blind = false;              // he could, but the dish of his side does not stand
    bool        voices = false;             // the server has them
    bool        botsLead = false;           // a bot may be named, too: he knows what to do with the lead
    bool        stays = false;              // he has said that he does not want to lead this squad, which a bot leads
};

// What stands somewhere else in every picture: docs/combat.md. All places go from 0 to 1 across the picture.
struct FieldNumber                          // of the damage, over the one to whom it was done
{
    double x = 0.5, y = 0.5;
    bool   free = false;                    // he cannot be seen: it stands beside the middle, which says nothing about where he is
    int    amount = 0, above = 0;           // above: how many newer ones he has
    double age = 0.0, seen = 1.0;           // seconds; 0 to 1
    bool   head = false, kill = false;
    bool   grows = false;                   // something has just been added to it
};

struct FieldMoves
{
    std::vector<FieldNumber> numbers;
    int    lost = 0;                        // hit points that he has just lost; 0: nothing to tell
    double lostSeen = 0.0;
    bool   barKnown = false;                // the bar of his life in the HUD
    double barLeft = 0.0, barTop = 0.0, barRight = 0.0, barBottom = 0.0;
    bool   framed = false;                  // who has killed him, while he is looked at
    double left = 0.0, top = 0.0, width = 0.0, height = 0.0;
};

struct FieldFight                           // of one against one other
{
    int    damage = 0, hits = 0, heads = 0, metres = 0;
    std::vector<int> shots;                 // the last ones
    double seconds = 0.0;
    std::string weapon, picture;
};

struct FieldKiller                          // who has killed him
{
    bool shown = false;
    bool may = false, watches = false;      // his key takes him there; he is there
    bool card = true;                       // and the server tells the rest of this
    int  left = -1;                         // seconds that he may still look; -1: until he is back
    std::string name, kit, squad;
    bool mate = false;                      // of his own side
    int  life = 0;                          // percent
    FieldFight got, gave;                   // from him, and what he himself had done to him
    std::string key;
};

// What a man of his squad or of his side has done in this round: docs/records.md
struct RecordDeed   { std::string name; int count = 0; double usual = 0.0; };           // the text "record.deed.<name>"; usual: of the side, on average
struct RecordWeapon { std::string name; int shots = 0, hits = 0, kills = 0; double metres = 0.0; };
struct RecordLoad   { std::string name; int rounds = 0, more = 0, whole = 0; };
struct RecordMoment { int ago = 0; std::string what, who, with; int amount = 0; };      // the text "record.moment.<what>"
struct RecordScreen
{
    bool there = false;
    int  player = -1, lives = -1, health = 0, breath = -1, underFire = -1;
    std::vector<RecordDeed>   deeds;
    std::vector<RecordWeapon> weapons;
    std::vector<RecordLoad>   loads;
    std::vector<RecordMoment> moments;
};

// Beside orders::Deed, which the wheel has: to repair is a deed of its own on the page of the commander alone.
const int kDeedRepair = 100;

struct CommandSquad                         // docs/commander.md
{
    int  number = 0, standing = 0;
    std::string name, leader, vehicle;
    std::vector<double> health;             // of each of its men, the leader first; 0: down, below 0: he waits to come in
    std::vector<std::pair<int, std::string>> men;       // likewise: their numbers and names
    std::vector<SquadMan> soldiers;         // likewise, with all that a list shows of them
    bool own = false, there = false;        // there: its leader is on the map
    double x = 0.0, z = 0.0;
    SquadDuty duty;                         // the order that lies there; of the commander, or else of its leader
    std::string job, place;                 // of its bots: command::jobName
    int  progress = -1, seconds = 0;        // command::Progress; -1: not told
    int  answer = 0;                        // of its leader, a player: 1 he has not said yet whether he takes the order, 2 he does
};

// The line of a scan on its way over the level: metres, from the middle of it. It goes to the east, or to the south; a strip has two edges.
struct ScanShow { double at = 0.0, low = 0.0, high = 0.0; bool south = false, returns = false, strip = false; };

struct CommandAsk                           // what one squad, or several, want of him
{
    std::string key, name, who, place;
    std::string wish, wished;               // of a vehicle: the one that they would like, and how that is called; empty: any
    std::string what, title, icon;          // of what the game has no request for: its name between client and server, and how it is called, and its picture; else empty
    bool   placed = true;                   // they say where
    int    type = 0, seconds = 0;
    std::vector<int> squads;
    std::vector<int> notches;               // of its dials, as they would like to have it; empty: they have not said it
    double x = 0.0, y = 0.0, z = 0.0;
};

// What he sets before he uses it, as the mod has written it (docs/command-assets.md). `times`: how much longer it takes with that notch until it is ready again.
// Notches, or a number that goes from `least` to `most` by `step`: command::Dial (AssetBook.h) has the same, and what it costs. Place -1: its own.
struct CommandDial
{
    std::string name;
    std::vector<std::string> notches;
    std::vector<double> times;
    int start = 0;
    double least = 0.0, most = 0.0, step = 0.0, low = 1.0, high = 1.0, own = 0.0;
    bool   goes() const { return step > 0.0; }
    int    places() const { return goes() ? static_cast<int>((most - least) / step + 0.001) + 1 : static_cast<int>(notches.size()); }
    double numberAt(int place) const { return place < 0 ? own : least + step * place < most ? least + step * place : most; }
    int    placeOf(double number) const
    {
        const int place = static_cast<int>((number - least) / step + 0.5);
        return number <= least || place < 0 ? 0 : place >= places() ? places() - 1 : place;
    }
    double costAt(int place) const
    {
        if (!goes())
            return place >= 0 && place < static_cast<int>(times.size()) ? times[place] : 1.0;
        if (place < 0)
            return 1.0;
        const double by = own > 0.0 ? own : 0.5 * (least + most), number = numberAt(place);
        return number <= by ? by > least ? low + (1.0 - low) * (number - least) / (by - least) : 1.0 : 1.0 + (high - 1.0) * (number - by) / (most - by);
    }
};

struct CommandRide                          // one of the vehicles that he can let fall (docs/command-assets.md)
{
    std::string vehicle, name, icon;        // vehicle: as the server calls it
    std::string why;                        // not now: "cooldown", "there" as many as may stand on the map, "empty" none left in this round, "few" players
    int  left = 0, whole = 0;               // seconds until the next one of it
    int  remain = -1, there = 0;            // in this round, -1: no end; how many stand on the map
};

struct CommandAsset                         // what he can use
{
    enum { Artillery, Drone, Vehicle, Crate, Scan };        // 5 and more: of the mod
    int  number = 0, left = 0, whole = 0, running = 0, damage = 0;       // seconds; damage: how many of them because something is damaged
    std::string name;
    bool lost = false, away = false;        // away: he is too far from what stands of his
    bool cut = false;                       // lost, for it stands at a flag that is not his any more
    int  back = 0;                          // cut, but the flag is his again: seconds until it serves
    bool runsFirst = false;                 // it is ready again so long after it is over, and not after it has begun
    std::string title, hint, icon, why;     // of the mod: a key of the texts or the text; why not now: "few" players, "empty"
    int  charges = -1;                      // that are left; -1: no end
    double wait = 0.0;                      // seconds until it is ready again, before the dials
    double follow = 0.0;                    // how much longer if it goes along with a squad; 0: it stays where it is
    double speed = 0.0;                     // of what can fly along a way: metres a second; 0: it cannot
    std::string path;                       // what it does at the end of that, without a dial that says it
    double lasts = 0.0;                     // seconds in the air, of what cannot be ready again before; a dial "duration" goes before it
    double radius = 0.0;                    // metres about the place, without a dial that says it; 0: a point
    bool   falls = false;                   // shells or a missile
    bool   men = false;                     // they come down there: those of the squad that he has chosen, else of his whole side
    bool   aims = false;                    // it flies, and he says where it shoots: commandShip()
    std::vector<CommandDial> dials;
    std::vector<CommandRide> rides;         // where the server lets him choose the vehicle
};

struct SquadMeans                           // what his commander can be asked for, how it stands with him, and what has become of it: docs/squads.md, "What he asks for"
{
    std::string id, name, icon, kind;       // id: of an asset of the mod, "" for those of the game; name: a text; kind: "artillery", "jam" ...: its picture, if the mod has none
    int  seconds = 0, whole = 0;            // until it is ready, and of how many
    int  running = 0;                       // seconds that it still works
    bool gone = false;                      // it does not come back by itself
    bool cut = false;                       // for what it hangs on is at a flag that is lost
    bool known = true;                      // false: the server says nothing of it
    bool placed = true;                     // he says where
    std::string why;                        // why not now, as CommandAsset::why
    int  charges = -1;                      // how many there still are
    std::vector<std::string> rides;         // the vehicles that can fall now
    int  answer = 0, since = 0;             // AskStand of Game/Orders/AskBook.h, and for how many seconds
    std::string place, reason;              // where he wants it; why not: a text, empty where the commander has only said no
    CommandAsset asset;                     // its dials: he says how he would like to have it
};

struct CommandPost                          // an installation
{
    int  number = 0, health = 0, standing = 0, total = 0, seconds = 0;
    int  cut = 0;                           // those at a flag that the side has lost: they do not serve it
    int  flag = -1;                         // mapinfo::Flag::id of that flag
    int  back = 0;                          // the flag is his again: seconds until they serve
    std::string name, who;                  // who is on his way to repair it
};

struct CommandAdvice { int number = 0, squad = 0, left = 0; std::string name, job, place, why; };

struct CommandNext { int squad = 0; bool holds = false; double x = 0.0, z = 0.0; };         // an order that waits for the one before it

struct CommandScreen
{
    bool commands = false, alive = false, speaks = false, bot = false, mayApply = false, mayVote = false, there = false;
    bool lived = false;                     // he has been in this round already: who is not there now is dead, and not only waiting for the first time
    std::string commander;
    int  side = 0, assist = -1, loose = 0;  // loose: of his side, without a squad
    double x = 0.0, z = 0.0;
    std::vector<CommandSquad>  squads;
    std::vector<CommandAsk>    asks;
    std::vector<CommandAsset>  assets;
    std::vector<CommandPost>   posts;
    std::vector<CommandAdvice> advice;
    std::vector<CardPerson>    people;
    std::vector<CardRing>      rings;
    std::vector<struct FieldMessage> log;   // what he has been told, the last one at the end
    bool jammed = false;                    // his map: docs/command-assets.md
    bool plans = false;                     // the server keeps orders that come one after the other:
    std::vector<CommandNext> then;
    bool looks = false;                     // and the cameras of his men,
    bool eyes = false;                      // which he can look through now
    double sky = 0.0;                       // metres from edge to edge of what he sees live from above at its nearest; 0: he does not, and why:
    std::string skyLost;                    // "dish", "flag", "far", "dead"; empty: it is not for him
    // How far he may go from what stands of his (docs/commander.md). post 0: as far as he likes; level 2: he has everything, 1: a radio, 0: his voice.
    struct Near { int level = 2, post = 0, link = 0, seconds = 0, metres = -1; bool stands = false; double x = 0.0, z = 0.0; } reach;
};

struct FieldSlice                           // of the wheel of the orders: docs/orders.md
{
    std::string name;                       // "attack": the text "order.attack", the picture order_attack.png
    bool        off = false;
    int         left = -1;                  // seconds until it can be had again; 0: ready, -1: not told
};

struct FieldSeat                            // whom he can choose with a number: a soldier of his squad, or a squad
{
    int         number = 0;
    std::string name, about;                // about: the class of a soldier, who leads a squad
    double      health = 0.0;
    int         metres = -1, men = 0;
    bool        picked = false, away = false, deaf = false;     // deaf: a player, who gets the orders of the squad alone
};

struct FieldRide                            // a vehicle that can fall, on the wheel
{
    std::string name, icon, why;            // why: not now, as CommandRide::why
    int  left = 0, remain = -1;
    bool on = false;
};

struct FieldWheel
{
    bool open = false, commander = false;
    int  deed = -1, means = -1;             // on which slice the mouse is
    double x = 0.0, y = 0.0;                // the mouse, 1: the rim
    std::vector<FieldSlice> deeds, meansOf; // clockwise from the top; the means from above
    std::vector<FieldRide> rides;           // while he is on that slice, and there is one to choose
    std::string kind, target;               // what he looks at: "flag2", its name
    int  metres = -1;
    std::string title;                      // of the list
    std::vector<FieldSeat> seats;
};

// Words of the radio: a text, or "\x1fkey\x1fpart\x1fpart", a text of the page with its parts in the places of #1 and #2; a part "@key" is one too.
struct FieldMessage
{
    std::string icon, tone, who, says, asks, yes, no;
    int    seconds = 0;                     // since it came
    double part = -1.0;                     // of its time that is left; below 0: it has none
    bool   chosen = false;                  // the keys answer this one
};

struct FieldGuess                           // an order that the line may mean
{
    int deed = -1, means = -1, left = -1;   // orders::Deed, orders::Means; left: seconds until it can be had
    std::string squad, place;
};

struct FieldRadio
{
    bool shown = false, all = false;
    std::vector<FieldMessage> messages;
    int  more = 0;                          // others that wait for an answer
    std::string yes, no, next;              // the keys, by the names of the settings
    bool line = false;
    std::string typed;
    std::vector<FieldGuess> guesses;
    int  picked = 0;
    bool commander = false;
};

struct FieldScreen                          // over the match while he plays
{
    bool shown = false;                     // he is in it, in a squad, and nothing else has the screen
    std::vector<SquadMan> men;              // as SquadScreen::men
    int  level = 1, list = 0;               // squads::Level and squads::Show: how much of it he wants
    int  says = 0;                          // while he talks himself: 1 to his squad, 2 to the commander
    // He lies there and can still be helped up.
    bool   down = false;
    int    left = -1;                       // seconds; -1: not told
    double part = 0.0;                      // of the time that he has, 0 to 1
    std::string medic, key;                 // who could help him and is near; the key to give up with
    int    metres = -1;                     // to him
    double gives = 0.0;                     // how much of the time he has held that key, 0 to 1
    bool   roams = false;                   // he is dead and looks around with the free camera; `key` makes it follow somebody
    double pace = 1.0;                      // how fast it flies, against what is normal
    bool   glides = false, bare = false;    // softly; bare: he has put away all that is drawn over the picture
    FieldKiller killer;
    std::string spawnKey;                   // opens the page of the spawn
    bool   jamMap = false, jamLock = false; // the enemy jams his map, his missile; the middle of the small map, in parts of the screen
    double mapX = 0.0, mapY = 0.0;
};

// The shaders that the engine makes ahead while the player is at the main menu. He need not wait for them.
struct ShaderWork
{
    enum Stage { None, Listing, Running, Paused };

    Stage stage = None;
    int   done = 0, total = 0;              // total: 0 until all are listed

    int percent() const { return total <= 0 || done <= 0 ? 0 : done >= total ? 100 : static_cast<int>(100.0 * done / total); }
    std::string count() const { return total > 0 ? std::to_string(done) + " / " + std::to_string(total) : std::string(); }
};

struct ModChoice                            // a mod that is on this computer, as its mod.desc has it
{
    std::string path, folder, name, about, version, icon;
    bool now = false;                       // the one that plays
};

class Game
{
public:
    virtual ~Game() {}

    virtual std::string player() = 0;                           // empty before a profile is chosen
    virtual std::vector<ProfileRow> profiles() = 0;
    virtual std::string login(int index, const std::string& password, bool remember) = 0;
    virtual std::string createProfile(const std::string& name) = 0;
    virtual std::string renameProfile(int, const std::string&) { return std::string(); }        // ProfileRow::index; of an account it cannot be done
    virtual bool playerOnline() { return false; }               // the profile that is chosen is that of an account
    virtual std::string deleteProfile(int index) = 0;
    virtual void logOut() = 0;

    virtual bool running() = 0;
    virtual void resume() = 0;
    virtual void leave() = 0;
    virtual void quit() = 0;
    virtual void originalMenu() = 0;
    virtual std::vector<ModChoice> mods() { return std::vector<ModChoice>(); }
    virtual void startMod(const std::string& /*path*/) {}   // the game closes, and comes back with that one and the same profile
    // Page::Leaving, between a game and the main menu: the name of its text, the level that is left, and how much of that is done.
    virtual std::string leaving(std::string& level, int& percent) { level.clear(); percent = 0; return "leave.menu"; }

    // The weather of a match, for tests alone (BF2_MENU_TESTS): whoever could call another one in a match would choose what the others
    // see. The name of its text, "" where there is nothing to choose; and the next one.
    virtual std::string weather() { return std::string(); }
    virtual void nextWeather() {}

    virtual std::vector<MapChoice> maps() = 0;
    virtual std::shared_ptr<const MapCard> card(const GameSetup& setup) = 0;    // the same one until something of it changes
    virtual bool sheet(GameSetup& setup) = 0;                   // the layout whose card is wanted on Page::Sheet
    // Seconds that the server has for "downTime" or "startDelay" where the player chooses nothing; -1: not told.
    virtual int standard(const std::string&) { return -1; }
    // Every vehicle of the mod that one drives, some more with each call; `done`: that is all of them.
    virtual const std::vector<CardRide>& ridesOfMod(bool& done)
    {
        static const std::vector<CardRide> none;
        done = true;
        return none;
    }
    // What the maps of the pages show, by the name of the setting, as "card.names" or "chief.soldiers": "0" never, "1" always, "2" from close by.
    virtual void showOnCard(const std::string& setting, const std::string& how) = 0;
    virtual std::string cardShows(const std::string& setting) = 0;
    virtual Matches matches() = 0;                              // of the profile, out of its file
    virtual void keep(const Matches& matches) = 0;
    virtual std::string create(const std::vector<GameSetup>& matches) = 0;     // one, or a list of maps that follow each other

    virtual void browse(const std::string& source) = 0;         // "inet", "lan", "favourites" or "history"
    virtual bool browsing() = 0;
    virtual bool servers(std::vector<ServerRow>& rows, long long& revision) = 0;    // false: as before
    virtual std::string join(const std::string& address, int hostPort, int queryPort, const std::string& password) = 0;
    virtual void setFavourite(const ServerRow& server, bool favourite) = 0;

    virtual Loading loading() = 0;
    // The level is there. True: pictures of it are made first, once for each level, and loading() is not ready until then.
    virtual bool makesPictures() { return false; }
    virtual bool entersAlone() = 0;                             // the player wants no click once the level is ready
    virtual void loaded() = 0;                                  // once, when it is: a sound, and quieter music
    virtual void countDown() = 0;                               // each second before entering alone
    virtual void enter() = 0;
    virtual std::string keyOf(const std::string& action) = 0;       // as BindingRow::first; empty: none
    virtual std::string commandKey(const std::string& deed) { (void)deed; return std::string(); }          // "attack": as keyOf, on the page of the commander
    virtual Round round() = 0;
    virtual void roundReady() {}                                // he has seen it: the match goes on. A game on this computer stands still until then
    virtual bool roundAuto() { return false; }                  // that by itself, once the next round has begun: a setting of his profile
    virtual void setRoundAuto(bool) {}

    // ---- where and with what the player comes into the game: Page::Spawn, docs/kits.md
    virtual SpawnScreen spawnScreen() { return SpawnScreen(); }
    virtual std::vector<FeedLine> feed() { return std::vector<FeedLine>(); }       // the newest one is the last
    virtual void spawnSide(int) {}                              // 1 or 2
    virtual void spawnClass(int) {}                             // in SpawnScreen::classes
    virtual void spawnItem(int, const std::string&) {}          // a place of the kit and SpawnItem::id
    virtual void spawnAt(int) {}                                // SpawnPlace::group
    virtual void spawnSquad(int) {}                             // SpawnSquad::id to join it, 0 to make one, -1 to leave his
    virtual void squadNamed(const std::string&) {}              // to make one with a name of his own; empty: with the next one of the game
    virtual void spawnFit(int, const std::string&) {}           // SpawnSlot::slot; on or off the weapon there
    virtual void spawnLock(bool) {}                             // the squad that he leads
    virtual void spawnAnswer(bool) {}
    virtual void spawnSay(int, const std::string&) {}           // SpawnLine::Side, Squad or All
    virtual int  talkKey(int) { return -1; }                    // the player's key for one of these, by its number in Windows; -1: another key
    virtual void spawnCommand(bool) {}                          // he applies for commander, or resigns
    virtual void spawnLook(int) {}                              // SpawnMate::player whose shoulder is looked over; -1: nobody's
    virtual bool spawnViews() { return false; }                 // whether a thing can stand before him in three dimensions
    virtual void spawnView(const SpawnView&) {}                 // before every picture while one does
    virtual void spawnNow(bool) {}                              // as soon as he may; false: he changes something first
    virtual void spawnClose() {}                                // a player who is in the game goes on
    virtual void spawnEnd() {}                                  // SpawnScreen::mayEnd
    virtual void spawnDismiss() {}                              // SpawnScreen::mayClose: the page goes, and nothing else happens
    virtual void spawnRoam() {}                                 // SpawnScreen::mayRoam: the page goes until he opens it again
    virtual double timeLeft() { return 0.0; }                   // seconds until the round is over; 0: it goes on until the tickets are
    virtual void spawnAlone(bool) {}                            // SpawnScreen::alone
    virtual void spawnOpen() {}                                 // the next weapon that his class unlocks: SpawnItem::opens

    virtual bool recordServed() { return false; }               // this server tells what the men of a squad or of a side do
    virtual unsigned int recordLook(int player) { (void)player; return 0; }     // he looks at the sheet of this one; another number: it is a new one
    virtual RecordScreen record() { return RecordScreen(); }
    virtual CareerScreen career() { return CareerScreen(); }
    virtual unsigned careerVersion() { return 0; }              // another one: career() tells something else
    virtual bool careerOpen(int place) { (void)place; return false; }           // one more weapon of that class
    virtual void forgetCareer() {}                              // it begins anew

    // ---- the weapons of his kit, beside that one: Page::Arsenal, docs/arsenal.md
    virtual bool arsenalPage() { return false; }
    virtual ArsenalThing arsenalHas(int) { return ArsenalThing(); }                             // what he has in that place now, with what is on it
    virtual ArsenalThing arsenalAs(int slot, const std::string& item) { ArsenalThing thing; thing.slot = slot; thing.item = item; return thing; }     // a weapon as it comes, with what is on it then
    virtual ArsenalSheet arsenalSheet(const ArsenalThing&) { return ArsenalSheet(); }
    virtual ArsenalThing arsenalPressed(const ArsenalThing& thing, const std::string&) { return thing; }        // SpawnFit::id: it goes on, or off
    virtual void arsenalTakes(const ArsenalThing&) {}
    virtual dice::hfe::arsenal::Scale arsenalScale() { return dice::hfe::arsenal::Scale(); }
    virtual ArsenalSpot arsenalSpot(const std::string&) { return ArsenalSpot(); }               // of a piece of this type (SpawnFit::type) on what is shown
    virtual std::string arsenalBack(const std::string& chosen) { return chosen.empty() ? std::string("soft") : chosen; }        // what is behind it; empty: only asked
    virtual void arsenalBehind(bool) {}                         // that page has the screen
    virtual int  cameraVolume(int percent) { return percent < 0 ? 70 : percent; }           // how loud the camera of a mate is; -1: only asked
    virtual bool arsenalViews() { return spawnViews(); }        // there it is shown while he lives, too

    // ---- his squad, the page beside that one: Page::Squad, docs/squads.md
    virtual bool squadPage() { return false; }                  // there is one
    virtual void pageTab(int) {}                                // 0: Page::Spawn, 1: Page::Squad, 2: Page::Arsenal
    virtual SquadScreen squadScreen() { return SquadScreen(); }
    virtual bool swingAt(int, double&) { return false; }        // likewise of a cone: how far its beam is from the middle of it
    virtual bool pulseAt(int, double& /*way*/, double& /*rest*/) { return false; }     // of pulses: how far the wave has come, 0 to 1, and how much of the wait after it is over
    virtual bool beamAt(int, double&) { return false; }         // CardRing::zone: where that beam points now, degrees from the top, clockwise
    virtual void mapWalk(double& across, double& down) { across = down = 0.0; }        // -1 to 1: the keys that move the map
    virtual int contactChanges() { return 0; }                  // grows when a drone has found another one: he is to be shown at once
    virtual void whereNow(std::vector<CardStand>&) {}       // with every picture of a page with a map
    virtual FieldScreen fieldScreen() { return FieldScreen(); }
    virtual FieldMoves fieldMoves() { return FieldMoves(); }
    virtual void mapWord(const std::string& /*word*/) {}        // what stands on the small map of the game while somebody jams it
    virtual FieldWheel fieldWheel() { return FieldWheel(); }        // for every picture while it is open
    virtual FieldRadio fieldRadio() { return FieldRadio(); }
    virtual bool commandPage() { return false; }
    virtual CommandScreen commandScreen() { return CommandScreen(); }
    virtual std::vector<CommandAsset> assetsExplained() { return std::vector<CommandAsset>(); }         // for one who is neither commander nor leader: what there is, for the help
    virtual bool commandOrder(const std::vector<int>& /*squads*/, int /*orders::Deed*/, double /*x*/, double /*z*/) { return true; }     // false: nobody has got it
    virtual bool cameraBroken() { return false; }               // he whose camera shows the picture has just been killed
    virtual void commandHolds(int /*CommandAsset::number*/) {}  // he sets it or aims with it; below 0: nothing. For each look at the page
    virtual void commandPick(const std::string& /*CommandRide::vehicle*/) {}           // for the next commandUse(); empty: the first one that is ready
    virtual void commandUse(int /*CommandAsset::number*/, double /*x*/, double /*z*/, const std::vector<int>& /*notches*/, int /*squad*/ = 0, int /*heading*/ = -1,
                            const std::vector<std::pair<double, double>>& /*way*/ = std::vector<std::pair<double, double>>()) {}      // squad: it goes along with that one
    virtual int commandSpots(double /*x*/, double /*z*/, double /*within, metres*/, double& /*atX*/, double& /*atZ*/, bool /*tells*/) { return 0; }      // commanding::spots
    virtual void commandMark(const std::string& /*"tank" of menu.marks*/, double /*x*/, double /*z*/) {}        // he has seen one there: his side is told, as from the map of the game
    virtual void commandSay(const std::string& /*of menu.words*/, const std::vector<int>& /*squads; none: all of them*/) {}
    virtual std::string commandSign(const std::string& /*of menu.marks*/) { return std::string(); }          // an image; empty: he is on foot
    virtual void commandAnswer(const std::string& /*CommandAsk::key*/, bool /*yes*/) {}
    virtual void commandAdvise(int /*number*/, bool /*yes*/) {}
    virtual void commandRepair(int /*CommandPost::number*/) {}
    virtual void commandPost(bool /*takes*/) {}
    virtual void commandVote() {}
    virtual std::string commandFilter(const std::string& chosen) { return chosen.empty() ? "day" : chosen; }        // "day", "night", "false"; empty: only asked
    // For after what they do now, in this order for each of them: docs/commander.md, "One after the other". `holds`: they defend that place, else they take it or go there.
    virtual bool commandThen(const std::vector<int>& /*squads*/, bool /*holds*/, double /*x*/, double /*z*/) { return true; }
    virtual bool shiftHeld() { return false; }
    virtual bool scanLine(ScanShow& /*now*/) { return false; }  // where the line of a scan stands that he is told of; for each picture
    virtual void commandSky(bool /*on*/, double /*x*/, double /*z*/, double /*wide*/, double /*high*/) {}       // metres of the whole picture; for each picture
    virtual bool commandShip(bool /*on*/) { return false; }     // the picture is what whoever aims the guns of his ship sees; for each picture. false: there is none
    // The wall of the cameras (docs/cameras.md): where the last picture of a squad is to be seen, in pixels of the page. For each picture.
    // What lies there in the picture of the camera, 0 to 1 from the left and from the top. false: the sky.
    virtual bool commandPoint(double /*across*/, double /*down*/, double& /*x*/, double& /*z*/) { return false; }
    virtual void fieldWords(const std::vector<std::string>&, const std::vector<std::string>&) {}    // the orders and the requests in his language
    // What a leader wants there: an order (orders::Deed) or something of the commander (orders::Means), the other one is -1; for these bots alone, or for all of his.
    virtual void squadAskFor(const std::string& /*SquadMeans::id*/, double /*x*/, double /*z*/) {}
    virtual void squadSet(const std::string& /*SquadMeans::id, or its kind*/, const std::vector<int>& /*notches*/) {}      // before he asks for it; empty: as the commander likes
    virtual bool squadOrder(int /*deed*/, int /*means*/, double /*x*/, double /*z*/, const std::vector<int>& /*bots*/) { return false; }
    virtual void squadLead(int) {}                              // SquadMan::player gets the lead
    virtual void squadTake() {}                                 // the player himself does
    virtual void squadStays() {}                                // or does not want to: he is not asked again
    virtual void squadFree(int) {}                              // SquadMan::player goes by the order of the squad again
    virtual void squadRemove(int) {}
    virtual void squadInvite(int) {}
    virtual void squadMute(int, bool) {}
    virtual void squadAnswer(bool) {}                           // SquadScreen::fromCommander

    virtual bool message(std::string& text) = 0;                // why the last game ended, in the game's own words
    virtual std::string gameText(const std::string& key, const std::string& otherwise) = 0;
    virtual void pageAct(const std::string&) {}                 // a button that the mod has put on a page: docs/pages.md, addButton
    // A group that the mod has made with hudBuilder (addHudNode): how large it is in lines of a screen of 1080, and drawn over the page or
    // pointed at, in pixels: left, top, width, height. `button`: 1 goes down, 2 comes up, 0 neither.
    virtual bool hudGroup(const std::string&, double&, double&) { return false; }
    virtual void drawHudGroup(const std::string&, const float*) {}
    virtual void pointAtHudGroup(const std::string&, const float*, float, float, int) {}
    virtual std::string title() = 0;                            // of the running mod
    virtual std::string version() = 0;
    virtual ShaderWork shaderWork() { return ShaderWork(); }
    // What a page does is said by what it is, sounds.<what> of contents.con; `at` is what the mod wants for the button that is pressed just now. docs/pages.md, "What is heard".
    void say(const std::string& what)
    {
        ++said;
        sound(at.empty() ? dice::hfe::pages::contents().word("sounds." + what) : at);
    }
    std::string at;
    int         said = 0;
    virtual void sound(const std::string& name) = 0;            // of Menu/MenuSounds.con or of GameSounds.con, a file, or none
    virtual std::vector<AssetOffer> assetsOfMod() { return std::vector<AssetOffer>(); }       // what its commanders have, whatever the map
    virtual bool readFile(const std::string& path, std::string& data) = 0;          // of the game and its archives
    virtual bool hasFile(const std::string& path) { std::string data; return readFile(path, data); }
    virtual std::vector<std::string> filesIn(const std::string&) { return std::vector<std::string>(); }        // and below, without that folder
};

} // namespace modernmenu

#endif // MENU_MODERN_GAME_H

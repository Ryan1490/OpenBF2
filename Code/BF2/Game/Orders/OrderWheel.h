// [CHOSEN, not recovered] docs/orders.md. The wheel of the orders: which slice the mouse is on, who is meant, and what an order becomes on its way to
// the game, whose own seven orders and four requests every server and every client knows. No engine: Code/Tests/order_wheel.cpp
#ifndef GAME_ORDERS_ORDERWHEEL_H
#define GAME_ORDERS_ORDERWHEEL_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace orders {

enum Deed { Attack, Cover, Go, Mount, Hold, Regroup, Follow, Destroy, kDeeds };         // clockwise, the first one at the top
enum Means { Artillery, Drone, Crate, Vehicle, kMeans };                                // outside of those, on the right, from above
enum Chair { Member, Leader, Commander };                                               // who has opened it

// SquadOrder::orderId of the game.
enum GameOrder { AsksArtillery = 0, AsksDrone = 1, AsksVehicle = 2, AsksCrate = 3, OrderMove = 4, OrderAttack = 5, OrderDefend = 6, OrderRepair = 7,
                 OrderDestroy = 8, OrderMine = 9 };        // no other one: the game ends itself for a place without a mark (OrderMarker.cpp)

struct Aim                                  // what he looks at
{
    enum Kind { Nothing, Ground, Flag, Machine, Post };     // Machine: a vehicle; Post: an installation
    Kind  kind = Nothing;
    int   side = 0;                         // 1: ours, 2: theirs, 0: nobody's
    int   object = -1;                      // its number on the network
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool  broken = false;                   // ours, and somebody could repair it
};

struct Act                                  // one thing that is sent
{
    enum Kind { ToSquad, FromCommander, Request, Bot, Stance, Use };
    Kind kind = ToSquad;
    int  order = 0;                         // GameOrder, for the first three
    int  who = -1;                          // Bot, Stance: a player, -1 all; FromCommander: a squad
    int  job = 0;                           // Bot: command::Job; Stance: command::Stance; Use: command::Asset
    enum Where { Nowhere, There, AtHimself } where = There;     // There: the aim
};

class Wheel
{
public:
    Wheel();
    // Which slices it has, clockwise from the top, and what the commander can be asked for, from above. All of them without this.
    void has(const std::vector<Deed>& deeds, const std::vector<Means>& asks);
    const std::vector<Deed>&  deeds() const { return m_deeds; }
    const std::vector<Means>& asks() const { return m_asks; }

    void opens(Chair chair, int rides = 0);         // rides: how many vehicles there are to choose from, docs/command-assets.md
    void closes() { m_open = false; }
    bool isOpen() const { return m_open; }
    Chair chair() const { return m_chair; }

    void moves(float right, float down);    // of the mouse, 1: from the middle to the rim
    void rolls(int notches);                // from the orders to the means, and through them; on the last one through the vehicles
    void picks(int number);                 // a soldier or a squad by its number, on and off
    bool picked(int number) const;
    const std::vector<int>& picks() const { return m_picks; }

    int  slice() const;                     // where in deeds() he is, -1: nowhere
    int  ask() const;                       // where in asks()
    int  deed() const { return slice() < 0 ? -1 : m_deeds[slice()]; }          // Deed, -1: none
    int  means() const { return ask() < 0 ? -1 : m_asks[ask()]; }              // Means, -1: none
    int  ride() const { return means() == Vehicle && m_rides > 0 ? m_ride : -1; }           // which vehicle, -1: whichever it is
    float x() const { return m_x; }
    float y() const { return m_y; }

    static float inner() { return 0.52f; }  // where the slices begin, and where the means do
    static float outer() { return 1.0f; }

private:
    bool  m_open = false;
    Chair m_chair = Member;
    float m_x = 0.0f, m_y = 0.0f;
    int   m_rides = 0, m_ride = 0;
    std::vector<int>   m_picks;
    std::vector<Deed>  m_deeds;
    std::vector<Means> m_asks;
};

const char* nameOf(Deed deed);              // "attack", as the pages and contents.con call it
const char* nameOf(Means means);            // "artillery"

// `bots` and `men`: whom he means, by the numbers of the players; both empty: all of his squad. `squads`: for a commander.
std::vector<Act> actsOf(Chair chair, Deed deed, const Aim& aim, const std::vector<int>& bots, const std::vector<int>& squads);
std::vector<Act> actsOf(Chair chair, Means means, const Aim& aim);
bool makesSense(Chair chair, Deed deed, const Aim& aim);

// ---- a line in which two letters of each word are enough: "b pow" is Bravo and Power Plant

struct Called { std::string name; int id; };        // a squad, a place, or something to do
struct Guess
{
    int squad = -1, place = -1, deed = -1, means = -1;         // indices into the lists; -1: not said
    int worth = 0;
};
// The best ones first; at most `most` of them. With a place and nothing to do: to attack it, to defend it, then the means.
std::vector<Guess> guesses(const std::string& text, const std::vector<Called>& squads, const std::vector<Called>& places, const std::vector<Called>& deeds,
                           const std::vector<Called>& means, std::size_t most);
// How well a word fits a name: 0 not at all; the beginning of the name is best, then that of one of its words. Without accents and capitals.
int fits(const std::string& typed, const std::string& name);

} // namespace orders
} // namespace hfe
} // namespace dice

#endif // GAME_ORDERS_ORDERWHEEL_H

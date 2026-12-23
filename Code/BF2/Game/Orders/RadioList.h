// [CHOSEN, not recovered] docs/orders.md. The radio: what is asked of him and what he is told, which of it a key answers, and which of it is shown.
// No engine: Code/Tests/order_radio.cpp
#ifndef GAME_ORDERS_RADIOLIST_H
#define GAME_ORDERS_RADIOLIST_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace orders {

struct Message
{
    std::string key;                    // the same thing again has the same one
    std::string icon, tone;             // order_<icon>.png; ask, advice, danger, good, plain
    std::string who, says, asks;        // as they are shown
    std::string yes, no;                // what the two keys do; empty: the general words
    bool   answers = false;             // it waits for one
    double lasts = 0.0;                 // seconds after the first time; 0: as long as it stands
    double left = -1.0, whole = 0.0;    // seconds, told by the game; left below 0: reckoned from `lasts`
    int    kind = 0, number = 0, other = 0;     // for whoever sends the answer
    float  x = 0.0f, y = 0.0f, z = 0.0f;
};

class Radio
{
public:
    // Everything that waits now: what is no longer among it has gone. One that was answered, or has been there for `lasts`, stays away until it has
    // been gone once.
    void stands(const std::vector<Message>& now, double time);
    void hears(const Message& one, double time);        // something he is told, for `lasts`
    void step(double time);
    void next(double time);                             // the key answers another one
    void answered(double time);
    void clear() { *this = Radio(); }

    const Message* chosen() const;                      // what a key answers: the oldest one, or the one he went to
    bool ready(double time) const;                      // it has been there for long enough to be the one he means

    struct Shown
    {
        const Message* message = 0;
        double age = 0.0, part = -1.0;                  // part: of its time that is left, below 0: it has none
        bool   chosen = false;
    };
    // At most `most`, the oldest first, the chosen one always among them. `more`: how many others wait for an answer.
    std::vector<Shown> shown(std::size_t most, double time, int& more) const;

private:
    struct Item { Message message; double since = 0.0; bool stands = false; };
    void choose(double time);

    std::vector<Item> m_items;
    std::map<std::string, double> m_done;               // answered or too old, and still standing
    std::string m_chosen;
    double m_chosenAt = 0.0;
};

} // namespace orders
} // namespace hfe
} // namespace dice

#endif // GAME_ORDERS_RADIOLIST_H

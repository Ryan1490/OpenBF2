// [CHOSEN, not recovered] AIX autoControllers. A message carries the number of a player in 8 bits, and the numbers of
// the autoControllers start at 256 (AutoControllerSeats.cpp): cut to 8 bits, 256 is player 0. No engine type here:
// Code/Tests/autocontroller_numbers.cpp runs it alone.
#ifndef GAME_GAMESERVER_AUTOCONTROLLERNUMBERS_H
#define GAME_GAMESERVER_AUTOCONTROLLERNUMBERS_H

namespace dice {
namespace hfe {
namespace autocontroller {

/// The number to put into a message: that of the player, or for an autoController one that nobody has. A client that
/// knows no such player does what the message says without an owner. Humans have the numbers from 0 up and bots those
/// from 255 down, so the search starts half way.
/// @param taken tells whether a player has a number.
template <class Taken>
int sentPlayerId(int id, Taken taken)
{
    if (id <= 0xFF)
        return id;
    int nobody = 127;
    while (nobody > 0 && taken(nobody))
        --nobody;
    return nobody;
}

} // namespace autocontroller
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_AUTOCONTROLLERNUMBERS_H

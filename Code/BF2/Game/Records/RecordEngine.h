// [CHOSEN, not recovered] docs/records.md. Ties Record.h to the match: the server counts, and shows a sheet to the player himself, to the leader of his
// squad and to the commander of his side, asked anew with each sheet that it sends.
#ifndef GAME_RECORDS_RECORDENGINE_H
#define GAME_RECORDS_RECORDENGINE_H

#include "Record.h"

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }

namespace records {

// ---- the server
void hit(const world::IPlayer& by, const std::vector<world::IPlayer*>& inside, const std::string& weapon, double damage, double metres, bool kills);
void wrecks(const world::IPlayer& by, const world::IObject& machine, const std::string& weapon, double metres);
void did(const world::IPlayer& by, Deed deed, Moment::What what, const world::IPlayer* whom);
void step();                                    // of its clock
void roundBegins();
void playerLeft(int player);
void askReceived(world::IPlayer* player, const void* data, unsigned int size);          // kAskBlock

// ---- the player of this computer
bool served();                                  // the server knows of sheets
void look(int player);                          // at the sheet of this one, as long as it is asked again; -1: at none
const Sheet& sheet();                           // the last one that has come; Sheet::player -1: none
unsigned int number();                          // another one with each that comes
void sheetReceived(const void* data, unsigned int size);        // kSheetBlock
void joins();                                   // another server, which has said nothing yet

} // namespace records
} // namespace hfe
} // namespace dice

#endif // GAME_RECORDS_RECORDENGINE_H

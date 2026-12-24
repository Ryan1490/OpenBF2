// [CHOSEN, not recovered] docs/commander.md. What a commander uses, and what stands at a flag that his side has lost, does not serve him until the flag is his
// again. It never goes over to whoever has taken it. The original game left it to the loser until somebody blew it up.
#ifndef GAME_COMMAND_POSTFLAGS_H
#define GAME_COMMAND_POSTFLAGS_H

namespace dice {
namespace hfe {

namespace world { class IObject; }

namespace command {

// On the server; `post`: a RemoteControlledObject. True for one that no flag owns, and on a client, which does not know.
bool postServes(world::IObject& post);
int  flagOfPost(world::IObject& post);          // the number of the flag that has put it there; -1: none
int  backOfPost(world::IObject& post);          // seconds until it serves again, now that its flag is back; 0: it is not, or it serves

void followPosts(double time);                  // looks at the flags, once a second
void postsAnew();                               // another round

// openbf2.command.lostFlag 1: as in the original game.
bool lostFlagServes();
void setLostFlagServes(bool on);

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_POSTFLAGS_H

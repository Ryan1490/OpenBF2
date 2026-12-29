#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: the brain's settings.
//
//   aiSettings.commanderSystem | squadSystem | botSystem  Legacy | Advanced     (ai\AIDefault.ai; Legacy by default)
//   aiSettings.setBrain <Group.name> <value> [<value> ...]                      (ai\Brain\*.ai)
//   aiSettings.botDifficulty <level | 0..4> [<team>]
//   aiSettings.reloadBrain                                                      (reads ai\Brain\*.ai again)
//
// Nothing here is required: a value that is not given keeps its default, an unknown name is written to
// BotBrain.log and ignored.

#include <string>
#include <vector>

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// group, name, default, lowest, highest
#define BRAIN_TUNING(X)                                                                                              \
    X(Arbiter, active, 1, 0, 1)             /* 0: the soldiers' layer runs but decides nothing */                    \
    X(Arbiter, side, 0, 0, 2)               /* 1 or 2: only that team's soldiers have the brain, to compare */         \
    X(Arbiter, inertia, 0.12f, 0, 1)        /* what runs already gets this much more */                              \
    X(Arbiter, floor, 0.2f, 0, 1)           /* an option below this is not worth it */                               \
    X(Arbiter, interval, 0.2f, 0.03f, 2)    /* seconds between two decisions of a bot */                             \
    X(Danger, halfLife, 2.2f, 0.2f, 20)     /* seconds for the pressure of fire to halve */                          \
    X(Danger, contactAge, 12, 1, 60)        /* seconds an enemy that went out of sight still counts */               \
    X(Danger, range, 150, 20, 500)          /* metres: enemies further away do not change how one moves */           \
    X(Danger, selfDefence, 45, 0, 100)      /* metres: an enemy in sight this close comes before any task */         \
    X(Danger, voice, 45, 0, 300)            /* metres over which a soldier tells others than his squad */            \
    X(Dive, range, 24, 0, 100)              /* metres from a burst */                                                \
    X(Dive, smallestBlast, 4, 0, 50)        /* metres of blast radius: less does not make one dive */                \
    X(Dive, longest, 2.8f, 0, 20)           /* seconds flat after a burst close by */                                \
    X(Dive, barrage, 15, 0, 200)            /* metres of blast radius: two such shells at one place are artillery, he runs from under it; 0: he stays down */ \
    X(Dive, clear, 75, 20, 200)             /* metres from the middle of a salvo that he runs to */                  \
    X(Dive, total, 9, 0, 60)               /* seconds of diving in a row before he leaves the place */              \
    X(Sight, standing, 320, 10, 5000)       /* metres at which a soldier becomes hard to notice */                   \
    X(Sight, crouched, 200, 10, 5000)                                                                                \
    X(Sight, prone, 110, 10, 5000)                                                                                   \
    X(Sight, still, 0.7f, 0.1f, 1)          /* times this when he does not move */                                   \
    X(Sight, look, 1.5f, 0.2f, 10)          /* seconds of one look */                                                \
    X(Posture, dangerRange, 150, 0, 500)                                                                             \
    X(Posture, crouchFrom, 22, 0, 300)      /* metres to his target from which he kneels to shoot */                 \
    X(Posture, lieFrom, 70, 0, 500)         /* and from which he lies down */                                        \
    X(Posture, sneakMetres, 10, 0, 60)      /* the last metres behind something low: bent */                         \
    X(Posture, watchCrouchAfter, 2, 0, 60)                                                                           \
    X(Pace, least, 6, 0, 60)                /* metres to go from which he runs */                                    \
    X(Pace, reserve, 0.3f, 0, 1)            /* breath he keeps when nothing presses, 0..1 */                         \
    X(Pace, fresh, 0.65f, 0, 1)             /* breath from which he runs again */                                    \
    X(Pace, corners, 22, 0, 60)             /* metres of his path he looks ahead for a straight line; 0 = retail */  \
    X(Pace, turns, 3, 0, 10)                /* metres before a sharp turn from which he does not run */               \
    X(Pace, span, 8, 2, 20)                 /* pieces of the map one search of the path spans; 2 = retail */         \
    X(Detour, active, 1, 0, 1)              /* 0: the original's wide circle round the middle of a vehicle */        \
    X(Detour, ahead, 4, 0.5f, 15)           /* metres of his way he asks his own collision about */                  \
    X(Detour, every, 0.2f, 0.03f, 5)        /* seconds between two such looks */                                     \
    X(Detour, stalled, 0.5f, 0.1f, 10)      /* seconds without getting on before he looks for another way */         \
    X(Detour, circling, 3, 1, 60)           /* seconds within the same few metres until he turns back */             \
    X(Detour, trapped, 4, 1, 60)              /* seconds within one metre until he jumps and pushes every way */     \
    X(Detour, margin, 0.12f, 0, 1)          /* metres he keeps off what he goes round, where there is room */        \
    X(Detour, radius, 14, 3, 40)            /* metres around him that he looks at first */                           \
    X(Detour, furthest, 30, 5, 80)          /* and when there is no way within that */                               \
    X(Detour, perFrame, 480, 20, 5000)      /* questions to the collision a frame, all soldiers together */          \
    X(Detour, steepest, 0.8f, 0.2f, 3)      /* metres up per metre on, over open ground: no soldier climbs more */   \
    X(Hear, active, 1, 0, 1)                /* 0: a noise means no more to them than in retail */                    \
    X(Hear, reach, 1, 0, 3)                 /* times as far as the mod says that a noise carries */                  \
    X(Hear, near, 22, 0, 100)               /* metres to a noise from which he walks, and turns round for it */      \
    X(Hear, keeps, 5, 1, 30)                /* seconds he has it in mind */                                          \
    X(Object, within, 45, 0, 200)           /* metres from which he shoots at a thing the mod points out to him, 0: never */ \
    X(Hear, radar, 1, 0, 1)                 /* 0: what the radars of the mod tell them turns no head */              \
    X(Eyes, seconds, 0.22f, 0, 1)           /* until he looks where he means to; half of it when startled; 0: at once */ \
    X(Eyes, aside, 40, 0, 90)               /* degrees off his way at most, walking */                               \
    X(Eyes, every, 3.5f, 0.5f, 60)          /* seconds between two looks aside */                                    \
    X(Board, furthest, 110, 0, 400)         /* metres to a vehicle worth the walk */                                 \
    X(Armour, range, 130, 0, 500)           /* metres at which a tank that has him in its sights makes him run */     \
    X(Armour, answer, 2.5f, 0, 100)         /* strength of a weapon worth standing up to it for */                   \
    X(Armour, hunts, 1, 0, 1)               /* 0: who has a launcher waits behind his cover as the others do */     \
    X(Armour, perTank, 2, 0, 8)             /* of a side who come back with a launcher for each tank it knows of; 0: as the original has it */ \
    X(Armour, wait, 4, 0, 60)               /* seconds out of its sight before he goes on */                         \
    X(Armour, charge, 45, 0, 200)           /* metres from which he runs at it with a charge, when it looks away */   \
    X(Cover, searchRadius, 20, 4, 60)       /* metres */                                                             \
    X(Cover, pause, 3, 0.5f, 30)            /* seconds between two searches of a bot */                              \
    X(Cover, perFrame, 2, 1, 20)            /* searches a frame, all bots together */                                \
    X(Cover, grid, 1, 0, 1)                 /* 0: only where straight walks end, as before */                        \
    X(Cover, there, 0.4f, 0.2f, 3)          /* metres from his place that will do */                                 \
    X(Cover, worst, 0.22f, 0, 1)            /* score below which a place is refused */                               \
    X(Cover, patience, 1.8f, 0, 60)         /* seconds in their sight on the way before he takes the nearest one */  \
    X(Cover, peeks, 1, 0, 1)                /* 0: he waits behind it until somebody shows himself, as before */        \
    X(Blind, gas, 6, 0, 60)                 /* metres he sees in tear gas */                                         \
    X(Cover, corners, 1, 0, 1)              /* 1: the corners of walls that the mesh knows are looked at as well */  \
    X(Cover, eyes, 1, 0, 1)                 /* 0: he looks towards them also when a wall is all he sees, as before */  \
    X(Cover, poses, 1, 0, 1)                /* 0: he does not lean, nor stand with his back to a wall */              \
    X(Blind, longest, 8, 0, 30)             /* seconds a flash blinds a bot at most; 0: not at all */                \
    X(Stun, longest, 8, 0, 30)              /* seconds a bomb of the mod stuns a bot at most; 0: not at all */       \
    X(Hit, unsteady, 0.3f, 0, 3)            /* seconds after a hit in which he aims badly; 0: a hit does not matter */ \
    X(Hit, loses, 0.6f, 0, 1)               /* and how much of his skill is gone meanwhile */                        \
    X(Suppress, active, 1, 0, 1)            /* 0: nobody fires at where he no longer sees anybody */                 \
    X(Suppress, weight, 1, 0, 5)            /* times what a round that passes close presses */                       \
    X(Fight, expose, 3.5f, 0.5f, 30)        /* seconds shooting from a cover before ducking */                       \
    X(Fight, duck, 1.6f, 0, 15)             /* seconds out of sight */                                               \
    X(Fight, lostAfter, 2.5f, 0.3f, 20)     /* seconds aiming at an enemy that went out of sight */                  \
    X(Fight, noShot, 3, 0.5f, 60)           /* seconds aiming without a shot before he gives it up */                \
    X(Fight, walking, 45, 0, 200)           /* metres: closer, he shoots on the way to his place */                  \
    X(Fight, close, 22, 0, 100)             /* metres: closer, he steps aside while he shoots */                     \
    X(Fight, stop, 90, 0, 300)              /* metres: on his way he stops for a few shots at an enemy this close */ \
    X(Fight, burst, 3, 0.5f, 30)            /* seconds he stands in the open for that */                             \
    X(Fight, beyond, 1.5f, 1, 4)            /* times maxRange he shoots from a rest, a round or two; 1: never further */    \
    X(Fight, beyondFrom, 70, 0, 1000)       /* metres: not with a weapon that reaches less */                             \
    X(Fight, gunStay, 12, 0, 120)           /* seconds he stays at a gun that stands there with nobody to shoot at */     \
    X(Fight, keepGun, 1, 0, 1)              /* his gun back in his hands after a medikit, a charge, a launcher */    \
    X(Hunt, active, 1, 0, 1)                /* 0: nobody goes after whoever hides near the place they hold or take */     \
    X(Hunt, within, 45, 5, 200)             /* metres to where he was seen last */                                        \
    X(Hunt, after, 6, 1, 60)                /* seconds without him before one goes; the bold sooner */                    \
    X(Hunt, longest, 40, 5, 60)             /* seconds after which he is not looked for any more */                       \
    X(Hunt, search, 5.0f, 0.0f, 60.0f)                 /* seconds the flag does not turn and nobody is in sight before they look for one, 0 = never */ \
    X(Hunt, grenade, 2.5f, 0, 30)           /* seconds without him before a grenade goes there; 0: none */                \
    X(Hunt, most, 2, 0, 8)                  /* of ours after the same man */                                              \
    X(Squad, boundMetres, 28, 5, 80)        /* from one cover to the next; shorter when pressed */                   \
    X(Squad, boundLongest, 7, 2, 60)        /* seconds one half waits for the other at most */                       \
    X(Squad, boundShortest, 1, 0, 30)                                                                                \
    X(Squad, pause, 0.6f, 0, 20)            /* seconds he looks around at a cover; more for the patient */           \
    X(Squad, pressure, 0.35f, 0, 1)         /* fire on one of them from which the halves take turns */               \
    X(Squad, closeBy, 55, 0, 300)           /* metres to an enemy in sight, the same */                              \
    X(Squad, travelMetres, 40, 10, 200)     /* metres ahead of each on the way */                                    \
    X(Squad, abreast, 4, 0, 20)             /* metres between two of them */                                         \
    X(Squad, cautionRange, 45, 0, 400)      /* metres to the objective from which bounds start without a contact */  \
    X(Squad, contactAge, 12, 1, 120)        /* seconds a contact keeps the squad in bounds */                        \
    X(Squad, holdRadius, 22, 5, 80)                                                                                  \
    X(Squad, siege, 70, 0, 300)             /* metres from a base nobody can take, when every flag is ours; 0 = hold */ \
    X(Squad, holdTime, 40, 5, 600)          /* seconds at a place before another one is looked for */                \
    X(Squad, settles, 10, 0, 120)           /* seconds another order has to stand before the squad turns round for it */ \
    X(Squad, together, 1, 0, 1)             /* 0: each comes back to life where the original sends him */            \
    X(Squad, tactics, 1, 0, 1)              /* 0: straight on, each for himself */                                   \
    X(Squad, lookouts, 1, 0, 1)             /* 0: while they hold a place nobody goes up to see who comes */         \
    X(Squad, door, 55, 20, 150)             /* metres from a defended place where they gather before they go */      \
    X(Squad, gather, 12, 0, 60)             /* seconds the first ones wait there for the others */                   \
    X(Squad, support, 25, 0, 120)           /* seconds one half shoots from there while the other goes */            \
    X(Sniper, perSide, 5, 0, 32)            /* of a side of 32 men, in proportion below: as many take the kit and a nest; 0: none */ \
    X(Sniper, nearest, 60, 20, 400)         /* metres from what his squad is after to his nest, at least */          \
    X(Sniper, furthest, 200, 40, 600)       /* and at most */                                                        \
    X(Sniper, shots, 6, 1, 50)              /* from one nest before he changes it */                                 \
    X(Sniper, stays, 60, 10, 1800)          /* seconds there without anybody to shoot at */                          \
    X(Sniper, close, 18, 0, 100)            /* metres: nearer than that he fights as any other, with his pistol */   \
    X(Sniper, trap, 1, 0, 1)                /* 0: no claymore where one comes up to him */                           \
    X(Sniper, rope, 1, 0, 1)                /* 0: no hook thrown up to a nest, no line down from it */               \
    X(Sniper, scopeSees, 2.6f, 1, 6)        /* times as far he makes out a man through his scope */                  \
    X(Room, posts, 1, 0, 1)                 /* 0: in a house he stands wherever he is, as before */                    \
    X(Room, share, 0.5f, 0, 1)              /* of a squad that holds a place, or comes up to it, goes into the houses there */ \
    X(Room, looks, 1, 0, 5)                 /* how often he looks out of a door or a window: 2 is twice as often */    \
    X(Room, within, 9, 2, 25)               /* metres he goes for a door or a window of the room he is in */           \
    X(Close, within, 14, 0, 40)             /* metres: whoever shows himself nearer than that he shoots it out with; 0: as before */ \
    X(Gear, active, 1, 0, 1)                /* 0: no mines, no traps, no glasses, whatever he carries */             \
    X(Rope, active, 1, 0, 1)                /* 0: they leave ropes and lines alone */                                 \
    X(Rope, throws, 1, 0, 1)                /* 0: they use those that hang, a player's above all, and throw none */   \
    X(Rope, follows, 1, 0, 2)               /* up and down after their leader: 1 = a player, 2 = a bot too, 0 = no */ \
    X(Supply, active, 1, 0, 1)              /* who runs short goes to a crate, a bag or a vehicle that has some */   \
    X(Supply, ammo, 0.25, 0, 1)             /* below that part of what his gun can have */                           \
    X(Supply, health, 0.4, 0, 1)            /* or below that health */                                               \
    X(Supply, range, 90, 0, 400)            /* metres to it at most */                                               \
    X(Squad, secure, 6, 0, 600)             /* seconds at a flag just taken before the next order */                 \
    X(Crew, active, 1, 0, 1)                /* 0: each picks a vehicle and a seat for himself, as in retail */       \
    X(Crew, reach, 60, 0, 200)              /* metres to a vehicle of the squad from which one gets a seat in it */  \
    X(Crew, wait, 12, 0, 60)                /* seconds the driver waits for those who have one */                    \
    X(Crew, lonely, 10, 0, 120)             /* and for somebody to come along when he is alone in it */              \
    X(Crew, gain, 8, 0, 120)                /* seconds a ride has to save to be worth it */                          \
    X(Crew, alone, 250, 0, 2000)            /* metres to go from which one takes a car without anybody else */       \
    X(Crew, dismount, 60, 10, 200)          /* metres before a flag to take where they get off */                    \
    X(Crew, room, 12, 0, 40)                /* metres from wall to wall where a vehicle may be left: less is a passage */ \
    X(Crew, detour, 200, 0, 2000)           /* metres the way round may be longer before it clears what stops a passage up */ \
    X(Crew, mends, 0.35, 0, 0.9)            /* the share of its health below which armour falls back to be mended, 0: never */ \
    X(Crew, stays, 0.08, 0, 0.5)            /* as long as it drives nobody gets out of armour above this share, 0: by the line of the mod alone */ \
    X(Crew, danger, 60, 0, 200)             /* metres from the way at which an enemy in sight stops a car */         \
    X(Crew, daring, 150, 0, 2000)           /* metres to go from which it drives past him all the same */            \
    X(Crew, patrol, 60, 10, 900)            /* seconds armour stays at a post while there is nothing to take */      \
    X(Cross, active, 1, 0, 1)               /* 0: each for himself over the water, by the shipped choice */          \
    X(Cross, swims, 60, 0, 1000)            /* metres at a stretch that a squad swims without a second thought */    \
    X(Cross, most, 300, 0, 5000)            /* and at the most, when no boat has come */                             \
    X(Cross, patience, 60, 0, 600)          /* seconds they wait for one on the shore */                             \
    X(Cross, reach, 700, 50, 3000)          /* metres to a boat that is worth the walk */                            \
    X(Cross, wait, 40, 5, 180)              /* seconds the one at its wheel waits for the others of his squad */     \
    X(Command, side, 0, 0, 2)               /* 1 or 2: only that side has a commander of ours, to compare */         \
    X(Command, seat, 1, 0, 1)               /* 0: no bot takes the post of commander; the side is led all the same */ \
    X(Command, seatFrom, 12, 2, 64)         /* men of the side from which one can be spared for it */                \
    X(Command, wait, 20, 0, 600)            /* seconds the post is free before a bot takes it */                     \
    X(Command, assist, 2, 0, 3)             /* a player at the post: 0 nothing, 1 proposes, 2 fills in, 3 decides */ \
    X(Command, takes, 60, 10, 3600)         /* seconds without a sign of him from which 2 does everything */         \
    X(Command, leaves, 45, 0, 600)          /* seconds from which 2 uses what is ready and the player has left */    \
    X(Command, leader, 30, 5, 600)          /* seconds a leader who is a player is gone before his bots go on */     \
    X(Command, offers, 45, 0, 600)          /* seconds an order waits for a leader who is a player; 0: he gets none */ \
    X(Command, promise, 90, 0, 600)         /* seconds such a leader is let wait for what is not ready, instead of a no */ \
    X(Command, style, 0.5f, 0, 1)           /* 0 careful, 1 daring */                                                \
    X(Command, sabotage, 1, 0, 1)           /* 0: nobody goes for their installations; in between, less often */     \
    X(Command, engineer, 350, 0, 5000)      /* metres from which one with a wrench is sent to a broken installation; 0: nobody */ \
    X(Command, think, 4, 1, 60)             /* seconds between two plans */                                          \
    X(Command, guns, 100, -1, 600)          /* seconds between two salvos he decides on himself, 60 in retail; -1: none */ \
    X(Command, again, 0.5f, 0, 1)           /* what a place is worth where shells came down in the last three minutes */ \
    X(Command, settles, 40, 0, 300)         /* seconds a mission stands before another one takes its place */        \
    X(Command, longest, 420, 60, 3600)      /* seconds for a mission of his own */                                   \
    X(Command, holds, 75, 10, 1800)         /* seconds a quiet place is held before the squad is free again */       \
    X(Orders, clears, 25, 5, 100)           /* what a leader tells his bots (docs/squads.md): metres round a mere place that they clear */ \
    X(Orders, clearHolds, 45, 0, 600)       /* and seconds without an enemy that they hold it */                     \
    X(Orders, coverNear, 20, 0, 150)        /* metres from a place, from where they cover it: from there, */         \
    X(Orders, coverFar, 60, 10, 200)        /* to there */                                                           \
    X(Orders, goStays, 30, 0, 600)          /* seconds they stay where they had to go at once, then they are free */ \
    X(Orders, rideReach, 12, 3, 60)         /* metres from where he points to an empty vehicle that he means */      \
    X(Orders, huntReach, 40, 5, 200)        /* and to one of the enemy that his side knows of */                     \
    X(Orders, huntKnown, 60, 5, 300)        /* seconds without a sight of that one until they give it up */          \
    X(Orders, huntOff, 40, 0, 200)          /* metres before it where they stop: the launchers and the charges go on from there */ \
    X(Command, knows, 25, 5, 120)           /* seconds an enemy who was seen counts for the plan */                  \
    X(Command, strike, 2.4f, 0.3f, 20)      /* what a place has to be worth for artillery: 0.9 a man at a flag, 0.6 a vehicle */ \
    X(Command, safe, 60, 10, 200)           /* metres of ours from where the shells come down (measured: up to 55) */ \
    X(Command, blast, 30, 5, 100)           /* metres round the middle that count */                                 \
    X(Command, spares, 150, 0, 1000)        /* metres round the flag where the other side comes in from the beginning: no shells of his own there and no gunship; 0: there too */ \
    X(Command, flight, 48, 0, 120)          /* seconds from the word to the last shell (measured: 16 to 46) */       \
    X(Command, scan, 45, -1, 600)           /* seconds between two scans; -1: none */                                \
    X(Command, drones, 0, -1, 600)          /* seconds between two drones besides their own time; -1: none */        \
    X(Command, men, 0, -1, 600)             /* seconds between two groups of men out of the sky, likewise */         \
    X(Command, ships, 0, -1, 600)           /* seconds between two gunships, likewise */                             \
    X(Command, drop, 260, 50, 5000)         /* metres to go from which a squad on foot asks for a vehicle */         \
    X(Command, jams, 40, -1, 600)           /* seconds between two drones that jam; -1: he uses none */              \
    X(Log, every, 1, 0, 1)                  /* 1: each choice in BotBrain.log; 0: only tasks and refusals */         \
    X(Log, follow, -1, -1, 1000)            /* a bot whose every decision is written; 1000: all, -1: nobody */       \
    X(Observer, active, 0, 0, 1)            /* BotStats.log: how bots behave, under either system */ \
    X(Observer, holds, -1, -1, 255)         /* to look at one: the bot with this player id keeps the place where he is now */ \
    X(Observer, looksX, 0, -20000, 20000)   /* and watches this one */ \
    X(Observer, looksZ, 0, -20000, 20000)

struct Tuning
{
#define X(group, name, value, low, high) float group##_##name = static_cast<float>(value);
    BRAIN_TUNING(X)
#undef X
};

Tuning& tuning();

enum Layer { LayerBot, LayerSquad, LayerCommander, kLayers };
bool& advanced(Layer layer);                // false = Legacy, the default
bool parseSystem(const std::string& name, bool& isAdvanced);

const Personality& personalityOf(unsigned int bot);
// The team's level: its own, or the one that goes with aiSettings.setBotSkill.
const Difficulty& difficultyOf(int side);
bool difficultyChosen(int side);
bool setDifficulty(const std::string& level, int side);     // side 0 = both
void applyAim();                            // after a change of level or system: whose shots follow the level

std::vector<VehicleSkill>& vehicleSkills();

// One line of ai\Brain\*.ai; false = unknown, with the reason in BotBrain.log.
bool set(const std::string& name, const std::vector<std::string>& values);
void resetSettings();                       // all defaults, before the files are read (again)
void logSettings();
void reload();                              // defaults, then the files, then a line in the logs

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice

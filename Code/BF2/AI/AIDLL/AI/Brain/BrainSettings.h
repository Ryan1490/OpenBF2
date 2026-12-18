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
    X(Danger, selfDefence, 30, 0, 60)       /* metres: an enemy in sight this close comes before any task */         \
    X(Danger, voice, 45, 0, 300)            /* metres over which a soldier tells others than his squad */            \
    X(Dive, range, 30, 0, 100)              /* metres from a burst */                                                \
    X(Dive, smallestBlast, 4, 0, 50)        /* metres of blast radius: less does not make one dive */                \
    X(Dive, longest, 4, 0, 20)              /* seconds flat after a burst close by */                                \
    X(Dive, total, 9, 0, 60)               /* seconds of diving in a row before he leaves the place */              \
    X(Sight, standing, 320, 10, 5000)       /* metres at which a soldier becomes hard to notice */                   \
    X(Sight, crouched, 200, 10, 5000)                                                                                \
    X(Sight, prone, 110, 10, 5000)                                                                                   \
    X(Sight, still, 0.7f, 0.1f, 1)          /* times this when he does not move */                                   \
    X(Sight, look, 1.5f, 0.2f, 10)          /* seconds of one look */                                                \
    X(Posture, dangerRange, 150, 0, 500)                                                                             \
    X(Posture, crawlMetres, 7, 0, 30)                                                                                \
    X(Posture, crawlPressure, 0.55f, 0, 1)                                                                           \
    X(Posture, proneRange, 35, 0, 300)                                                                               \
    X(Posture, watchCrouchAfter, 1.5f, 0, 60)                                                                        \
    X(Cover, searchRadius, 20, 4, 60)       /* metres */                                                             \
    X(Cover, pause, 3, 0.5f, 30)            /* seconds between two searches of a bot */                              \
    X(Cover, perFrame, 2, 1, 20)            /* searches a frame, all bots together */                                \
    X(Cover, worst, 0.22f, 0, 1)            /* score below which a place is refused */                               \
    X(Fight, expose, 3.5f, 0.5f, 30)        /* seconds shooting from a cover before ducking */                       \
    X(Fight, duck, 1.6f, 0, 15)             /* seconds out of sight */                                               \
    X(Fight, lostAfter, 2.5f, 0.3f, 20)     /* seconds aiming at an enemy that went out of sight */                  \
    X(Squad, boundMetres, 17, 5, 60)                                                                                 \
    X(Squad, boundLongest, 14, 3, 60)       /* seconds */                                                            \
    X(Squad, boundShortest, 2, 0, 30)                                                                                \
    X(Squad, cautionRange, 90, 0, 400)      /* metres to the objective from which bounds start without a contact */  \
    X(Squad, contactAge, 20, 1, 120)        /* seconds a contact keeps the squad in bounds */                        \
    X(Squad, holdRadius, 22, 5, 80)                                                                                  \
    X(Squad, holdTime, 75, 10, 600)         /* seconds at a place before another one is looked for */                \
    X(Squad, secure, 30, 0, 600)            /* seconds at a flag just taken before the next order */                \
    X(Squad, lone, 2.5f, 0, 20)             /* seconds a soldier alone waits between two bounds */                   \
    X(Log, every, 1, 0, 1)                  /* 1: each choice in BotBrain.log; 0: only tasks and refusals */         \
    X(Log, follow, -1, -1, 1000)            /* a bot whose every decision is written; 1000: all, -1: nobody */       \
    X(Observer, active, 0, 0, 1)            /* BotStats.log: how bots behave, under either system */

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

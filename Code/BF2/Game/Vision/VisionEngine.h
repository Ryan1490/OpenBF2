// [CHOSEN, not recovered] docs/visions.md. What the player of this computer sees by now, and what is warm around him; on the server, which bots see through smoke.
#ifndef GAME_VISION_VISIONENGINE_H
#define GAME_VISION_VISIONENGINE_H

#include "VisionBook.h"
#include "../../Math/Vec3.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {

namespace io { class PlayerInput; }
namespace world { class IObject; class IPlayer; }
struct VisionLook;

namespace vision {

void says(const std::string& model, const std::string& line, const std::vector<std::string>& words);         // ObjectTemplate.vision.*, ObjectTemplate.heat.*
void levelEnds();
const VisionBook& book();

// Both images: what he holds, or the seat that he has, shows warmth through smoke, as far as that. For bots; a player sees for himself.
bool throughSmoke(world::IPlayer& player, float metres);

// The night, for bots: openbf2.vision.darkness of a level, 0: it is as light as ever.
float darkness();
float atNight(world::IPlayer& player);              // metres that he sees through it with what he holds or the seat that he has; 0: he has nothing for it
bool  lit(const Vec3& place, bool goggles);         // somebody stands there with a lamp or a laser that one sees, with goggles or without

#if !DEDICATED
void started();
void stopped();
void frame();                                       // once for every picture of the game
bool pressed(const std::string& key);               // a key as the options name it; true: it was for this
void released(const std::string& key);              // empty: all of them, the window has lost the keyboard
void moves(long x, long y);                         // counts of the mouse
bool takes(io::PlayerInput& input);                 // true: the wheel is open, and the mouse was for that
bool amplifies();                                   // the player of this computer sees infrared light now, by this or with the goggles of the game
// What shines there for him: the beacons of soldiers, vehicles and all else that has some, as they are in this moment.
struct Shining
{
    Vec3                    at;
    float                   strength = 1.0f, metres = 0.0f;  // 0 to 1; to his eye
    const world::IObject*   on = 0;
};
void beacons(const Vec3& eye, std::vector<Shining>& out);
// For a picture from somewhere else, that of a camera: `place` is its rows, the eye the fourth.
void through(const std::string& kind, float range, const float place[16], VisionLook& look);
void fired(world::IObject& weapon);                 // a shot leaves it, on this computer's picture of the game

struct Seen
{
    bool  has = false;                              // what he looks through has several ways to see
    Kind  kind = Day;
    float battery = 100.0f;                         // 0 to 100
    float range = 0.0f;                             // metres
    struct Way { Kind kind = Day; std::string key; bool on = false; };
    std::vector<Way> ways;                          // all that it has
    bool  wheel = false;                            // he holds the key and chooses among them
    int   pointed = -1;                             // at which of them
};
const Seen& seen();
#endif

} // namespace vision
} // namespace hfe
} // namespace dice

#endif // GAME_VISION_VISIONENGINE_H

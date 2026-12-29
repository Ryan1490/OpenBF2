// [CHOSEN, not recovered] docs/kits.md. Where the game is seen from while a player chooses his place, and how the view goes into his
// soldier. No engine: the caller tells what a line meets. Code/Tests/spawn_views.cpp
#ifndef GAME_KITS_SPAWNVIEWS_H
#define GAME_KITS_SPAWNVIEWS_H

#include "../MapViews.h"

namespace dice {
namespace hfe {
namespace spawnviews {

typedef mapviews::View  View;
typedef mapviews::Point Point;
typedef mapviews::Eye   Eye;

// How many things have a point within the box around them: a line passes between the leaves of a tree and under a wing, and the view should not.
typedef std::function<int(const Point& at)> Around;

// A place on the ground, seen from behind it and a little above. `ahead`, degrees, is where one would look from there: another
// direction is taken when that one has something behind the place or a wall in front of it, `aside` degrees away from it at most.
// Where the place itself is in a wall or in the middle of a building, a free one near it.
View place(const Point& ground, float ahead, const Eye& eye, float aside = 180.0f, const Around& around = Around());

// Where the way into a soldier begins: behind his eyes, with nothing between.
View into(const View& eyes, const Eye& eye);

// A body on the ground, seen from above by whoever looked along `from` when he died.
View above(const Point& body, const View& from, const Eye& eye);

// Through the camera on the helmet of somebody whose head is there: before his face, so that his hands and his weapon are seen and not himself. It comes
// back to him where something is right before him.
View eyes(const Point& head, float yaw, float pitch, const Eye& eye);

// The roof over somebody who sits in a vehicle, metres above his eyes; 0: there is none. `under` says how far below a place, so many metres above his
// eyes, its hull begins, negative: nowhere. What turns high above it is no roof.
float roofOver(const std::function<float(float high)>& under);

// Likewise on the roof of his vehicle, a little behind where he sits, so that some of it is in the picture; without a roof as on a helmet. `up`: that of
// the vehicle, which leans.
View mounted(const View& his, const Point& up, float roof, const Eye& eye);

// Over the right shoulder of somebody whose head is there, `high` metres above his feet, and who looks along yaw and pitch; closer to
// him where something is behind him. `size`: metres to the right of his head, above it and behind it.
struct Shoulder { float aside, up, back; };
View shoulder(const Point& head, float high, float yaw, float pitch, const Eye& eye, const Shoulder& size = Shoulder{ 0.34f, 0.05f, 0.66f });

// He lies there: from where he was looked at, a little further off and from above. `yaw` as before he fell.
View fallen(const Point& body, float yaw, const Eye& eye);

// A vehicle, from behind and above; `radius` is that of the whole of it.
View behind(const Point& middle, float radius, float yaw, const Eye& eye);

// Somebody seen from the side where the one stood whom he has hit: on foot he is as high as half of the picture, a little to the side of the line between
// the two, with his weapon in sight. `feet`: where he stands, `tall`: metres from there to his head, `radius`: of his vehicle, 0 on foot. `toward`: the way
// to the one who was hit, degrees. `field`: the height of the picture, radians. `aside`: how far beside that line one looks from, degrees; it is kept from
// one picture to the next while nothing comes between, 1000: not known yet.
View facing(const Point& feet, float tall, float radius, float toward, float field, const Eye& eye, float& aside);

// From one view to another; the turn takes the short way.
View between(const View& from, const View& to, float part);

// Goes after something that is moved in steps: evenly, and without falling behind when it runs. For each axis; `speed` belongs to `at`.
void follow(float target, float seconds, float& at, float& speed);

float eased(float part);                    // 0 to 1, slow at both ends

// The view can go there through the air in a moment: it is near, and nothing is in the way. Otherwise one picture has to give way
// to the other.
bool glides(const View& from, const View& to, const Eye& eye);

} // namespace spawnviews
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_SPAWNVIEWS_H

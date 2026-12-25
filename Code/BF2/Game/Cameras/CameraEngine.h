// [CHOSEN, not recovered] docs/screens.md. The cameras and the screens that stand in the level or are part of a vehicle: found by the lines that their templates have
// (CameraBook). On the computer of a player it says which picture is drawn next and what the screens show; on the server, what is sent to somebody who looks at one.
#ifndef GAME_CAMERAS_CAMERAENGINE_H
#define GAME_CAMERAS_CAMERAENGINE_H

#include "../../Math/Vec3.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }
namespace geom { class IMemeTexture; }

namespace cameras {

const unsigned int kAskBlock = 0x43414D41u;         // "CAMA", client to server: the name of the camera that he looks at, or nothing
const unsigned int kAnswerBlock = 0x43414D42u;      // "CAMB", server to client: "v 1", then the name that it serves, or nothing

void says(const std::string& model, const std::string& line, const std::vector<std::string>& words);         // ObjectTemplate.camera.*, ObjectTemplate.screen.*
void called(world::IObject& object, const std::string& name);                       // Object.cameraName, in the files of a level
void shows(world::IObject& object, const std::vector<std::string>& names);          // Object.screenCameras
void replaced(world::IObject& object);                                              // the game takes it away and puts one of its own there, which has these names then
void levelEnds();
void modAnew();                                     // its templates are read again

// ---- the server
void askReceived(world::IPlayer* player, const void* data, unsigned int size);
bool watched(world::IPlayer& player, Vec3& place, float& reach);                    // he looks through a camera that is served to him, and it is there
void playerLeft(int player);

#if !DEDICATED
// ---- the player of this computer
void started();                                     // it answers the renderer from now on
void stopped();
void joins();
void answerReceived(const void* data, unsigned int size);
void frame();                                       // once for every picture of the game, when it is known from where it is seen

struct Signal
{
    bool        there = false;                      // the camera is known
    float       strength = 0.0f;                    // 0: lost, to 1
    std::string name;
};
// The picture of a camera, for the HUD: drawn for as long as somebody asks for it. Null: it has none yet. A camera of the vehicle that he sits in goes before one of the level.
geom::IMemeTexture* pictureOf(const std::string& name, Signal& signal);
Signal              signalOf(const std::string& name);

// The screen of the world nearest to him that is live. False: there is none.
struct Front { std::string camera; float strength = 0.0f; int number = 0, count = 0; };
bool                front(Front& front);
geom::IMemeTexture* sheetOf(const std::string& layer, int& width, int& height);     // what that layer of the HUD is drawn onto; null: no live screen has it, and it need not be drawn
bool                nextCamera();                   // of the screen that he looks at; false: at none that is near and has several
bool                any();                          // the level has cameras or screens
#endif

} // namespace cameras
} // namespace hfe
} // namespace dice

#endif // GAME_CAMERAS_CAMERAENGINE_H

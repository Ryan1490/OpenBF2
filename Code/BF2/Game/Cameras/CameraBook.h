// [CHOSEN, not recovered] docs/screens.md. Cameras on the objects of a map or of a vehicle, and screens that show what they see: what a mod writes of them, and the sums of where
// they look. No engine here: Code/Tests/camera_book.cpp.
#ifndef GAME_CAMERAS_CAMERABOOK_H
#define GAME_CAMERAS_CAMERABOOK_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace cameras {

struct Lens                                         // a camera on an object
{
    std::string name;                               // as a screen or a HUD calls it; a map gives one that stands in it another
    float       place[3] = { 0.0f, 0.0f, 0.0f };    // metres to the right, up and ahead of the object
    float       turn[3] = { 0.0f, 0.0f, 0.0f };     // degrees: to the right, up, leaning
    float       field = 60.0f;                      // degrees from the left edge of its picture to the right
    float       sweep = 0.0f, every = 12.0f;        // degrees to either side, seconds there and back
    float       reach = 250.0f;                     // metres that it draws
    bool        ownSide = false;                    // only for the side that holds the flag beside it
    std::string vision;                             // day, night, thermal, thermalBlack, fusion
    float       lens = 0.10f, grain = 0.10f, lines = 0.10f, grey = 0.25f;                           // what it makes of the picture, 0 to 1
};

struct Display                                      // a screen on an object
{
    std::string              name;
    float                    place[3] = { 0.0f, 0.0f, 0.0f };           // of its middle
    float                    turn[3] = { 0.0f, 0.0f, 0.0f };            // 0: it faces the front of the object
    float                    width = 0.6f, height = 0.34f;              // metres
    std::vector<std::string> cameras;               // whose pictures it shows, one after the other
    std::string              layer;                 // a layer of the HUD over them, or alone
    float                    every = 8.0f;          // seconds from one camera to the next
    float                    range = 25.0f;         // metres from which it is live
    float                    light = 1.0f;
    float                    rate = 12.0f;          // pictures in a second
    int                      wide = 512, high = 288; // dots
};

struct Model
{
    std::vector<Lens>    lenses;
    std::vector<Display> displays;
};

// What the lines ObjectTemplate.camera.* and ObjectTemplate.screen.* have said, by the name of the template.
class CameraBook
{
public:
    static const std::vector<std::string>& lines();                     // camera.add, screen.place, ...: all there are
    // False: nothing has changed, and `complaint` says why.
    bool         says(const std::string& model, const std::string& line, const std::vector<std::string>& words, std::string& complaint);
    const Model* of(const std::string& model) const;
    bool         empty() const { return m_models.empty(); }
    void         clear() { m_models.clear(); }
    std::vector<std::string> modelsWith(bool displays) const;

private:
    std::map<std::string, Model> m_models;          // names in small letters
};

std::string small(const std::string& text);

// What a level has said of objects that the game takes away and puts back as its own, as it does with everything that can be destroyed: found again by kind and place.
class Kept
{
public:
    struct One
    {
        std::string              model;
        float                    at[3] = { 0.0f, 0.0f, 0.0f };
        std::string              name;              // of its camera
        std::vector<std::string> shows;             // on its screens
    };
    void       keep(const One& one);
    const One* find(const std::string& model, const float at[3]) const;                    // the nearest within a metre
    void       clear() { m_all.clear(); }
    int        count() const { return static_cast<int>(m_all.size()); }

private:
    std::vector<One> m_all;
};

// Matrices as the engine has them: rows right, up, ahead, the place, each with a fourth number.
void eyeOf(const Lens& lens, const float object[16], double seconds, float out[16]);
bool isBefore(const float corners[4][3], const float eye[3]);           // its picture is on that side
bool looksAt(const float corners[4][3], const float eye[3], const float ahead[3], float margin);      // the line of his look meets it, or passes that near, in widths of it
void cornersOf(const Display& display, const float object[16], float corners[4][3]);      // left top, right top, left foot, right foot, as one sees it
int  shownAt(int cameras, float every, double seconds);                                     // which one
float upFrom(float across, float shape);                                                    // the field from the top of a picture to its foot, degrees in, radians out

} // namespace cameras
} // namespace hfe
} // namespace dice

#endif // GAME_CAMERAS_CAMERABOOK_H

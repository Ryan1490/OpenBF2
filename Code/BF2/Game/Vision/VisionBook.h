// [CHOSEN, not recovered] docs/visions.md. What a mod writes of how a weapon, a seat, a sight or a camera sees: by day, with amplified light, by warmth; and of what is warm.
// No engine here: Code/Tests/vision_book.cpp.
#ifndef GAME_VISION_VISIONBOOK_H
#define GAME_VISION_VISIONBOOK_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace vision {

enum Kind { Day, Night, Thermal, ThermalBlack, Fusion, kKinds };
const char* kindName(Kind kind);
bool        kindNamed(const std::string& name, Kind& kind);
inline bool warm(Kind kind) { return kind >= Thermal; }                 // it shows warmth
inline bool amplified(Kind kind) { return kind == Night || kind == Fusion; }        // it shows infrared lamps, lasers and beacons

const int kKeys = 9;                                // PIVision1 to PIVision9

struct Sense
{
    Kind kind = Day;
    int  key = 0;                                   // 0: only the key that goes from one to the next
};

struct Device
{
    std::vector<Sense> senses;                      // the first one is what it begins with
    std::string        transition = "fade";         // cut, fade, iris, blur
    float              seconds = 0.35f;
    float              range = 900.0f;              // metres at which warmth is lost in the noise
    float              battery = 0.0f, charge = 0.0f;       // seconds of use, and until it is full again; 0: it never runs out
    bool               throughSmoke = false;
    bool               zoomed = false;              // only while he looks through its sight
    std::string        sound;
};

struct Spot                                         // of an object that is warmer than the rest of it
{
    enum Of { Engine, Barrel } of = Engine;
    float heat = 1.0f;                              // 0 to 1
    float place[3] = { 0.0f, 0.0f, 0.0f };          // metres to the right, up and ahead of the object
    float radius = 1.0f;
};

struct Warmth
{
    float             body = -1.0f;                 // 0 to 1; below 0: nobody has said it
    float             wreck = -1.0f;
    float             warms = 20.0f, cools = 150.0f;        // seconds until its engine is warm, and cold again
    std::vector<Spot> spots;
};

struct Beacon                                       // a small lamp on an object that only who sees by amplified light sees
{
    float place[3] = { 0.0f, 0.0f, 0.0f };
    float every = 1.2f;                             // seconds from one flash to the next; 0: it shines all the time
    float reach = 600.0f;                           // metres
};
// 0 to 1, how bright it is at that moment. `number`: of its object, so that they do not all flash at once.
float flash(const Beacon& beacon, double now, int number);

class VisionBook
{
public:
    static const std::vector<std::string>& lines();                     // vision.add, ..., heat.body, ...
    bool          says(const std::string& model, const std::string& line, const std::vector<std::string>& words, std::string& complaint);
    const Device* device(const std::string& model) const;               // null: it sees as ever
    const Warmth* warmth(const std::string& model) const;
    const std::vector<Beacon>* beacons(const std::string& model) const;
    bool          hasBeacons() const { return !m_beacons.empty(); }
    bool          empty() const { return m_devices.empty(); }
    void          clear() { m_devices.clear(); m_warm.clear(); m_beacons.clear(); }
    bool          has(int key) const;                                   // one of them has that key: only then the options show it

private:
    std::map<std::string, Device> m_devices;        // names in small letters
    std::map<std::string, Warmth> m_warm;
    std::map<std::string, std::vector<Beacon> > m_beacons;
};

// ---- what one looks through now
class Goggles
{
public:
    // Another weapon, seat or sight; null: none that sees otherwise. It comes back to what it was set to the last time.
    void hold(const std::string& model, const Device* device);
    // A key; false: this device has nothing for it. The same one again goes back to the first.
    bool press(int key);
    bool next();
    bool choose(int sense);                         // by its place in the device
    void step(double seconds, bool usable);         // usable: he looks through its sight, or need not
    void forget();

    Kind  now() const { return m_now; }             // what the picture shows
    float shown() const { return m_shown; }         // 0 to 1: how far the change has got
    float battery() const;                          // 0 to 100
    const Device& device() const { return m_device; }
    bool  has() const { return m_has; }
    Kind  chosen() const;
    int   changes() const { return m_changes; }

private:
    struct Kept { int sense = 0; double charge = 1.0; };
    Kept&       kept() { return m_kept[m_model]; }
    std::string                 m_model;
    Device                      m_device;
    bool                        m_has = false;
    std::map<std::string, Kept> m_kept;
    Kind                        m_now = Day, m_wanted = Day;
    float                       m_shown = 1.0f;
    int                         m_changes = 0;
};

// The wheel on which he chooses one of them while he holds the key. The HUD of the mod draws it.
class Wheel
{
public:
    void  opens(int count) { m_count = count; m_x = m_y = 0.0f; }
    void  closes() { opens(0); }
    bool  isOpen() const { return m_count > 0; }
    void  moves(float right, float up);             // of the mouse, 1: from the middle to the rim
    int   pointed() const;                          // the first one is above, the others follow clockwise; -1: he is in the middle
    float x() const { return m_x; }
    float y() const { return m_y; }

private:
    int   m_count = 0;
    float m_x = 0.0f, m_y = 0.0f;
};

// What letting go of the key of the next one does: the place in the list of what he points at, or one of these two.
enum { kNextWay = -1, kSameWay = -2 };
int letGo(const Wheel& wheel, double held);

// How warm an engine is, 0 to 1, some seconds later.
float engineAfter(float now, bool runs, float seconds, const Warmth& warmth);
// And a barrel: each shot adds to it.
float barrelAfter(float now, int shots, float seconds);

} // namespace vision
} // namespace hfe
} // namespace dice

#endif // GAME_VISION_VISIONBOOK_H

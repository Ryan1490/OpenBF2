// [CHOSEN, not recovered] docs/weather.md. What the weather of a match (Game/Weather/Weather.h) does to the picture: the colours
// of a map, its sky, what falls, what lies on things, and the wind in the plants. While a map has the weather it was made
// with, nothing here draws, and no value of the game is touched.
//
// It is drawn with the engine's own shaders (docs/engine-shaders.md) and needs them.

#ifndef GEOM_WEATHER_WEATHERFX_H
#define GEOM_WEATHER_WEATHERFX_H

#include "CloudField.h"

#include "../../Game/Weather/Weather.h"
#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace dx9rend { struct EngineTexture; struct TextureAtlasEntry; }
namespace world { class IObject; }
namespace weather { struct Shared; }
namespace geom {
namespace weatherfx {

// openbf2.weatherLook.* (WeatherFxConsole.cpp)
struct Settings
{
    int   clouds;                       // 0 a sheet, 1 to 3 a volume, ever finer: CloudPictures.h
    bool  cloudShade;                   // on the ground
    float drops;                        // the share of them that is drawn
    bool  surfaces;                     // water and snow on things
    int   ground;                       // 1 to 4, how finely: colours alone, relief and puddles, rings and mirrored clouds, more of both
    int   tracks;                       // of soles and wheels in the snow: 0 none, 1 near, 2 all around, 3 further
    int   fog;                          // 1 to 4, the mist on the ground: even, in hollows, in banks, with the light of the sun in it
};
Settings& settings();

// For the length of a picture: gives the map the colours of the weather, and takes them back.
class Frame
{
public:
    explicit Frame(double seconds);     // since the last one
    ~Frame();

private:
    Frame(const Frame&);
    Frame& operator=(const Frame&);
};

// Whether this picture shows a weather.
bool active();
// Whether this graphics card can draw one: it has room for the shaders and for what they read.
bool drawable();
// The same and that the engine's shaders are there, and the game is told (weather::canBeSeen). Before the first picture too: who joins a match
// tells its server while there is none yet.
bool tellIfSeen();

// What falls around the camera and how wet the ground is there, 0 to 1; false: this map has the weather it was made with.
bool fallsHere(float& rain, float& snow, float& wet);

// How much of the sun comes through the clouds to the camera, 1 without any.
float sunLeft();                        // through clouds and sand

// What is left of their light to the trunks of the trees, which mirror the one that the map has for its buildings four times over.
// 1.0 without weather.
float trunkLight();

// The wind that leaves are drawn with, from the one that the game has for them. Their shader multiplies it by the time since
// the map began: handed on as it is, each gust would shake the trees.
float leafWind(float shipped);

// How much faster and wider the grass sways.
struct Sway { float faster, wider; };
Sway sway();

// The water and the snow on what belongs to `root`, 0 to 1, and how much rain falls on it now. Both grow under the open sky and
// go under a roof. `inside`: seen from inside a vehicle.
void soak(world::IObject* root, const Vec3& position, bool firstPerson, bool inside, float out[3]);
void tellSoldier(const float soaked[3]);                        // what the player of this game holds, for the log

// In the order of a picture.
void drawRoofs();                       // before anything reads them: the clouds and their shade too
void drawAir();                         // the mist, after the shadows of the sun
void markSky(bool begin);               // around the drawing of the sky
void drawSky();
void drawFall();

// What the mist on the ground leaves of a light from there, 1 without any. For smoke, sparks and what else is drawn by shaders that know
// nothing of it, those of a mod too: they thin out by that much.
float throughMist(const Vec3& place);
// Smoke is many pictures over each other: each has to lose more for the whole to lose that much.
inline float smokeThroughMist(const Vec3& place)
{
    const float left = throughMist(place);
    return left * left;
}
// The metres within which it hides a spot on a wall. 0: it hides none.
float mistHides();
// For a shader that knows nothing of it but the fog of the map, as the one of an editor's ground: that fog, as near as the mist around here is, as if
// it were the same everywhere. The four numbers of postProductionGetFogState; false: they are as they stand.
bool evenFog(float range[4]);
// The four of `own` for this sight in metres. false: that fog is nearer already.
bool nearerFog(const float own[4], float sight, float given[4]);
// An effect of smoke or dust by its name, its picture (`part`: what it has of an atlas, or 0) and its two colours, for the light of this picture.
// `asked`: how much of the light for smoke it asks for, `lit`: how much of it its shader does multiply the colours with, 0 to 1 both. One of snow
// gets the light of the snow on the ground (SnowInAir.cpp), the others what they ask for.
struct SnowPuff
{
    float strength;                     // how bright the brighter of its colours is on a clear day, where 1 is white; 0: not one of snow
    float left;                         // what is left of that colour
};
SnowPuff paintSmoke(const std::string& name, const dx9rend::EngineTexture* texture, const dx9rend::TextureAtlasEntry* part, float* first, float* second,
                    float asked, float lit);
// The strength that the game gives the lower end of each puff of it: `low`, of `high` at the upper one.
float lowerEndOf(const SnowPuff& puff, float high, float low);
void forgetSnow();
// Nothing of what is at this place is seen from here, for the clouds that it flies in.
bool inClouds(const Vec3& place);
// What all of the weather leaves of a light from there: rain, snow, mist, sand and clouds. 1 without any.
float leftOf(const Vec3& place);
// The weather lets one make out who is there: by the rule that the bots have (weather::sees).
bool findable(const Vec3& place);

// Gives an ID3DXEffect the weather, once per picture and effect. Effects without the WeatherData parameter are left alone.
void applyTo(void* d3dxEffect);

// The pictures of the sky that things mirror, under these clouds (WeatherMirrors.cpp). The second one gives them back.
void dimMirrors(float cloud, float storm);
void forgetMirrors();
// The colour that they have straight above, on a clear day, 0 to 1. False: this level has none.
bool skyAbove(float color[3]);

// Makes what the first order would stop the picture for, behind the loading screen.
void prepareLevel();
void forgetLevel();
void releaseDeviceObjects();

// Between WeatherFx.cpp and WeatherDraw.cpp.
struct Look
{
    bool   shown;                       // in this picture
    double seconds;                     // since the last one
    double clock;                       // of the weather
    weather::Levels levels;             // for the camera: above the clouds the sun shines
    weather::Layer  layer;              // the clouds over it
    float  over;                        // how much of them is below it, 0 to 1
    float  wet, cover;
    float  sunLeft, sunMean, trunks;    // what the clouds leave of the sun: over the camera, and on the whole
    float  sunInSand;                   // and what sand in the air leaves of that
    float  skyShare, sunShare;          // of the light that a colour has baked in, a place under the sky and the sun is left so much
    float  groundSky;                   // how bright the light of the sky on the ground is, as its shader gets it
    Vec3   smoke;                       // the light that the map has for smoke and dust, on a clear day
    float  flash;                       // of all the lightning there is now, at the camera
    float  windX, windZ;                // metres per second, where it goes
    Vec3   sun;                         // the way to it
    float  haze[3];                     // the fog as this picture has it, 0 to 1
    clouds::Field   field;
    clouds::Colours colours;
};
extern Look g_look;

struct Bolt
{
    Vec3   place;                       // on the ground
    double age;
    float  strength;
    bool   inside;
    unsigned number;
    float  light;                       // 0 to 1, now
};
// Those that light this picture.
const std::vector<Bolt>& bolts();
const weather::Weather* current();
const weather::Shared* shared();
void heights(float& low, float& top);   // of the level: its deepest ground and its highest roof

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_WEATHERFX_H

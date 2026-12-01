// rainManager console properties. [CHOSEN, not recovered]: RendDX9.dll 1.50 creates RainManager and
// calls its reset, update and render, but binds no console object, so nothing can switch the rain on.
// The property names and types follow the BF2142 1.51 RendDX9.dll bindings (0x1007E761..0x1008009A in
// that image), so a BF2142 level Weather.con drives the recovered setters. The three 2142 random wind
// rows (randomness, maxRandomChange, randomDeviationAngleSpeed) have no 1.50 counterpart and are not
// bound.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"

#include "Rain/RainManager.h"

#include "../../RendDX9Abi/HfeAbi.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace geom {

namespace {

const char kRainManagerConsoleTag[] = "geom.rainManager";

// [CHOSEN, not recovered] Input limits. The recovered setters were never reachable: a cell extent near
// zero divides by zero while scattering particles or never leaves the cell wrap loop.
const int   kMaxParticleCount = 100000;
const float kMinCellExtent    = 0.1f;

inline IRainManager* rain() { return asRainManager(g_RainManager); }

inline bool rainActive() { return g_RainManager != 0; }

// [CHOSEN, not recovered] render() binds the vertex buffer without a null test, and there is no
// buffer without particles, so the rain is only enabled while the particle count is above zero.
void setRainEnabled(bool enabled)
{
    rain()->setEnabled(enabled && rain()->getParticleCount() != 0);
}

// [CHOSEN, not recovered] Particle positions and the vertex buffer are only rebuilt when the rain is
// enabled. A change that affects them while it runs enables it again, as BF2142 rebuilds after a
// property change.
void rebuildRunningRain()
{
    if (rain()->getEnabled())
        setRainEnabled(true);
}

bool getRainEnabled() { return rain()->getEnabled(); }

int getRainParticleCount() { return static_cast<int>(rain()->getParticleCount()); }
void setRainParticleCount(int count)
{
    if (count < 0)
        count = 0;
    else if (count > kMaxParticleCount)
        count = kMaxParticleCount;
    rain()->setParticleCount(static_cast<unsigned int>(count));
    rebuildRunningRain();
}

Vec4 getRainCellCenter() { return rain()->getCellCenter(); }
void setRainCellCenter(const Vec4& v) { rain()->setCellCenter(v); }
Vec3 getRainCameraOffset() { return rain()->getCameraOffset(); }
void setRainCameraOffset(const Vec3& v) { rain()->setCameraOffset(v); }

inline float atLeastMinExtent(float value)
{
    return value < kMinCellExtent ? kMinCellExtent : value;
}

Vec3 getRainCellExtents() { return rain()->getCellExtents(); }
void setRainCellExtents(const Vec3& v)
{
    Vec3 extents;
    extents.x = atLeastMinExtent(v.x);
    extents.y = atLeastMinExtent(v.y);
    extents.z = atLeastMinExtent(v.z);
    rain()->setCellExtents(extents);
    rebuildRunningRain();
}

Vec3 getRainPointScale() { return rain()->getPointScale(); }
void setRainPointScale(const Vec3& v) { rain()->setPointScale(v); }
Vec4 getRainParticleColor() { return rain()->getParticleColor(); }
void setRainParticleColor(const Vec4& v) { rain()->setParticleColor(v); }
float getRainParticleSize() { return rain()->getParticleSize(); }
void setRainParticleSize(float v) { rain()->setParticleSize(v); }
float getRainParticleMaxSize() { return rain()->getParticleMaxSize(); }
void setRainParticleMaxSize(float v) { rain()->setParticleMaxSize(v); }

Vec3 getRainFallDirection() { return rain()->getFallDirection(); }
void setRainFallDirection(const Vec3& v)
{
    rain()->setFallDirection(v);
    rebuildRunningRain();          // the streak lines bake the direction into the buffer
}

float getRainFallSpeed() { return rain()->getFallSpeed(); }
void setRainFallSpeed(float v) { rain()->setFallSpeed(v); }
float getRainFadeOutFactor() { return rain()->getFadeOutFactor(); }
void setRainFadeOutFactor(float v) { rain()->setFadeOutFactor(v); }
Vec3 getRainDeviationAmplitude() { return rain()->getDeviationAmplitude(); }
void setRainDeviationAmplitude(const Vec3& v) { rain()->setDeviationAmplitude(v); }
Vec2 getRainDeviationSpeed() { return rain()->getDeviationSpeed(); }
void setRainDeviationSpeed(const Vec2& v) { rain()->setDeviationSpeed(v); }
bool getRainFrozen() { return rain()->getCellCenterFrozen(); }
void setRainFrozen(bool v) { rain()->setCellCenterFrozen(v); }

// [CHOSEN, not recovered] Switching one debug or line mode off selects the point mode, so the off
// value only acts on the mode that is on. A script may then set cellDisplay and lineDisplay in
// either order.
bool getRainDrawCells() { return rain()->getDrawCells(); }
void setRainDrawCells(bool v)
{
    if (v || rain()->getDrawCells())
        rain()->setDrawCells(v);
}
bool getRainDrawLines() { return rain()->getDrawLines(); }
void setRainDrawLines(bool v)
{
    if (v || rain()->getDrawLines())
        rain()->setDrawLines(v);
}

float getRainLineLength() { return rain()->getLineLength(); }
void setRainLineLength(float v)
{
    rain()->setLineLength(v);
    rebuildRunningRain();
}

// IRainManager has no texture getter, so the console keeps the name it passed on.
std::string& rainTextureName()
{
    static std::string name;
    return name;
}
std::string getRainTexture() { return rainTextureName(); }
void setRainTexture(const std::string& name)
{
    rainTextureName() = name;
    rain()->setTexture(name);
}

// Access 1, unlike weatherManager's 2: the typed client console reaches these rows as well as level
// scripts. They only change what this client draws.
BF2_CONSOLE_OBJECT("rainManager", 1, 0)

// In the BF2142 registration order.
BF2_CONSOLE_PROPERTY_FN(enabled, bool, rainActive(),
                        getRainEnabled(), setRainEnabled, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleCount, int, rainActive(),
                        getRainParticleCount(), setRainParticleCount, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(pos, Vec4, rainActive(),
                        getRainCellCenter(), setRainCellCenter, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(offset, Vec3, rainActive(),
                        getRainCameraOffset(), setRainCameraOffset, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(emitRadius, Vec3, rainActive(),
                        getRainCellExtents(), setRainCellExtents, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleScale, Vec3, rainActive(),
                        getRainPointScale(), setRainPointScale, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleColor, Vec4, rainActive(),
                        getRainParticleColor(), setRainParticleColor, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleSize, float, rainActive(),
                        getRainParticleSize(), setRainParticleSize, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleMaxSize, float, rainActive(),
                        getRainParticleMaxSize(), setRainParticleMaxSize, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleVelocity, Vec3, rainActive(),
                        getRainFallDirection(), setRainFallDirection, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(particleSpeed, float, rainActive(),
                        getRainFallSpeed(), setRainFallSpeed, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(fadeOutRange, float, rainActive(),
                        getRainFadeOutFactor(), setRainFadeOutFactor, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(maxDeviation, Vec3, rainActive(),
                        getRainDeviationAmplitude(), setRainDeviationAmplitude,
                        kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(angleSpeed, Vec2, rainActive(),
                        getRainDeviationSpeed(), setRainDeviationSpeed, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(freeze, bool, rainActive(),
                        getRainFrozen(), setRainFrozen, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cellDisplay, bool, rainActive(),
                        getRainDrawCells(), setRainDrawCells, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(lineDisplay, bool, rainActive(),
                        getRainDrawLines(), setRainDrawLines, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(lineLength, float, rainActive(),
                        getRainLineLength(), setRainLineLength, kRainManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(texture, std::string, rainActive(),
                        getRainTexture(), setRainTexture, kRainManagerConsoleTag)

} // anonymous namespace

bool registerRainManagerConsoleObjects()
{
    return mainConsoleObjects->registerConsoleObjects(
        consoleBindingList(kRainManagerConsoleTag));
}

bool unregisterRainManagerConsoleObjects()
{
    return mainConsoleObjects->unregisterConsoleObjects(
        consoleBindingList(kRainManagerConsoleTag));
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9

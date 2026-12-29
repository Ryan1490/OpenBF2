// Ballistic aiming. Evidence: libaidll.so 1.5.3153 (ia-32), Aimer.cpp, 0x1C7120..0x1C8EA0
// (see Aimer.h). Read from the Ghidra decompile and checked against objdump where Ghidra hides x87
// precision (getFiringDirection's impact time is `double time + float t`, 0x1C8134..0x1C8143).

#include "Aimer.h"
#include "../AIUtils/TickArithmetic.h"
#include "../../../../Platform/X87Compat.h"

// <iostream>'s ios_base::Init object is this TU's static initialisation and teardown (ELF
// 0x1C8EA0, __tcf_0 0x1C8F00, _GLOBAL__I 0x1C8F30).
#include <iostream>

#include <cmath>
#include <float.h>       // _finite (MSVC)
#include <vector>

#include "../../../../Core/PlatformCompat.h"   // _finite elsewhere
#include "../../../../Math/Polynom.h"

#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x4B7724 (.data, file scope in Aimer.cpp): 0.95 pi, the elevation limit. dice's spelling.
static float WIERD_ANGLE_CONSTANT = 2.984513f;

namespace {

// [CHOSEN, not recovered] the image's inlined `x*x + y*y + z*z` sqrt (with its sqrtf retry when
// the x87 fsqrt yields NaN; the retry gives the same value).
inline float length3(float x, float y, float z)
{
    return std::sqrt(x * x + y * y + z * z);
}

#if DEDICATED && !defined(_MSC_VER)
// FUCOMI/FUCOMPI with JAE: an unordered pair is not greater or equal.
inline bool quietGreaterEqual(bf2x87::Real a, bf2x87::Real b)
{
    return !bf2x87::isNaN(a) && !bf2x87::isNaN(b) && a >= b;
}
#endif

inline float timeStep()
{
    // IBFTimer slot +0xC (getTimeIncrease), narrowed to float as the image does.
    return static_cast<float>(static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getTimeIncrease());
}

} // namespace

// ELF 0x1C7120.
Aimer::Aimer()
{
    m_drag = 0.0f;
    m_gravity = 0.0f;
    m_speed = 1.0f;
    m_nSamples = 0;
    m_time = 0.0;
    m_relativePos.x = 1.0f; m_relativePos.y = 0.0f; m_relativePos.z = 0.0f;
    m_targetVelocity.x = 0.0f; m_targetVelocity.y = 0.0f; m_targetVelocity.z = 0.0f;
    m_shooterVelocity.x = 0.0f; m_shooterVelocity.y = 0.0f; m_shooterVelocity.z = 0.0f;
    m_relativeDir.x = 1.0f; m_relativeDir.y = 0.0f; m_relativeDir.z = 0.0f;
    m_forward.x = 0.0f; m_forward.y = 0.0f; m_forward.z = 1.0f;
    m_grenade = false;
    m_angle = 666.0f;
    m_flag69 = false;
    // AIDLL.dll 0x1011E36E stores 0x3C8EFA35; ELF 0x1C71BC loads the same word at 0x49D568.
    m_angleStep = 0.01745329238474369049072265625f;
    // +0x04 and +0x58 are not written.
}

// ELF 0x1C72A0.
Aimer::~Aimer()
{
}

// ELF 0x1C72C0.
bool Aimer::setTargetData(const Vec3& relativePos, const Vec3& targetVelocity, const Vec3& shooterVelocity,
                          const Mat4* transform, double time)
{
    m_nSamples = 1;
    m_relativePos = relativePos;
    m_relativeDir = relativePos;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 001C731C..001C7394: live unit test, stored zero test and live reciprocal.
    tick_arithmetic::normal3(m_relativeDir);
#else
    const float lengthSq = m_relativeDir.x * m_relativeDir.x + m_relativeDir.y * m_relativeDir.y
                         + m_relativeDir.z * m_relativeDir.z;
    if (std::fabs(lengthSq - 1.0f) >= 1.1920929e-07f)
    {
        if (std::fabs(lengthSq) < 1.1920929e-07f)
        {
            m_relativeDir.x = 0.0f; m_relativeDir.y = 0.0f; m_relativeDir.z = 0.0f;
        }
        else
        {
            const float inv = 1.0f / std::sqrt(lengthSq);
            m_relativeDir.x *= inv; m_relativeDir.y *= inv; m_relativeDir.z *= inv;
        }
    }
#endif
    m_targetVelocity = targetVelocity;
    m_shooterVelocity = shooterVelocity;
    m_forward.x = 0.0f; m_forward.y = 0.0f; m_forward.z = 1.0f;
    m_time = time;
    if (transform)
    {
        // (0, 0, 1) rotated by the transform's upper 3x3 (row vector times matrix).
        const float* m = transform->m;
#if DEDICATED && !defined(_MSC_VER)
        m_forward=tick_arithmetic::transform(m_forward,m); // ELF 001C73FF..001C745A
#else
        const float fx = m_forward.x, fy = m_forward.y, fz = m_forward.z;
        m_forward.x = fx * m[0] + fy * m[4] + fz * m[8];
        m_forward.y = fx * m[1] + fy * m[5] + fz * m[9];
        m_forward.z = fx * m[2] + fy * m[6] + fz * m[10];
#endif
    }
    return true;
}

// ELF 0x1C74C0. The squared-speed drag applies when the INITIAL speed is above 200.
bf2x87::AIExtendedReturn Aimer::getImpactTime(float distance, float speed)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x1C74C0..0x1C75C3, compared instruction by instruction: only the timer
    // step is stored (float); velocity, step, remaining distance and time stay on
    // the x87 stack through the loop and the time is returned in ST0. The
    // quadratic drag test reads the initial speed once (SETA).
    using namespace bf2x87;
    const bool quadratic = quietGreater(wide(speed), wide(200.0f));
    const float dt = timeStep();
    Real left = wide(distance);
    Real time = wide(0.0f);
    Real v = wide(speed);
    while (quietGreater(left, wide(0.0f)))
    {
        const Real dragTerm = quadratic ? mul(v, v) : v;
        Real next = sub(v, mul(mul(dragTerm, wide(m_drag)), wide(dt)));
        if (quietGreater(wide(0.0f), next))
            next = wide(0.0f);
        const Real step = mul(mul(add(v, next), wide(0.5f)), wide(dt));
        if (quietGreaterEqual(wide(0.0f), step) || quietGreater(left, mul(wide(1000.0f), step)))
            return wide(1000.0f);
        time = quietGreater(step, left) ? add(time, mul(div(left, step), wide(dt))) : add(time, wide(dt));
        left = sub(left, step);
        v = next;
    }
    return time;
#else
    const float dt = timeStep();
    float time = 0.0f;
    float v = speed;
    while (distance > 0.0f)
    {
        float dragTerm = v;
        if (speed > 200.0f)
            dragTerm = v * v;
        float next = v - dragTerm * m_drag * dt;
        if (next < 0.0f)
            next = 0.0f;
        const float step = (v + next) * 0.5f * dt;
        if (step <= 0.0f || 1000.0f * step < distance)
            return 1000.0f;
        time += (distance < step) ? (distance / step) * dt : dt;
        distance -= step;
        v = next;
    }
    return time;
#endif
}

// ELF 0x1C75D0. Trapezoidal integration in timer steps; the drag is linear in the velocity up to
// an initial speed of 200 and quadratic (current |v|) above.
void Aimer::getPredictedImpactPosition(Vec3 velocity, float time, Vec3& out) const
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 001C760E, SQRTF fallback 001C7965: compare the live root with zero and 200;
    // only the timer result is stored before the integration loop.
    const Real initialSpeed = rootFloat(add(add(mul(wide(velocity.x), wide(velocity.x)),
        mul(wide(velocity.y), wide(velocity.y))), mul(wide(velocity.z), wide(velocity.z))));
    out = {0.0f, 0.0f, 0.0f};
    if (initialSpeed == wide(0)) return;
    const bool quadratic = quietGreater(initialSpeed, wide(200));
    float dt = timeStep();
    while (quietGreater(wide(time), wide(0))) {
        if (quietGreater(wide(dt), wide(time))) dt = time;
        Vec3 loss = {0.0f, 0.0f, 0.0f};
        if (m_drag != 0.0f) {
            Real x = wide(velocity.x), y = wide(velocity.y), z = wide(velocity.z);
            if (quadratic) {
                // ELF 001C7736, SQRTF fallback 001C78B8: the root stays live.
                const Real magnitude = rootFloat(add(add(mul(x, x), mul(y, y)), mul(z, z)));
                x = mul(x, magnitude); y = mul(y, magnitude); z = mul(magnitude, z);
            }
            // 001C7794..001C779E: the complete drag increments spill to float.
            loss = {store(mul(mul(x, wide(m_drag)), wide(dt))),
                    store(mul(mul(y, wide(m_drag)), wide(dt))),
                    store(mul(mul(z, wide(m_drag)), wide(dt)))};
        }
        // 001C77C0..001C788B: new velocity stays live for the trapezoid;
        // scratch FSTS copies do not replace the registers used by the sums.
        const Real zeroStep = mul(wide(0), wide(dt));
        const Real nx = add(sub(wide(velocity.x), wide(loss.x)), zeroStep);
        const Real ny = add(sub(wide(velocity.y), wide(loss.y)), mul(wide(m_gravity), wide(dt)));
        const Real nz = add(sub(wide(velocity.z), wide(loss.z)), zeroStep);
        out.x = store(add(mul(mul(add(wide(velocity.x), nx), wide(0.5f)), wide(dt)), wide(out.x)));
        out.y = store(add(mul(mul(add(wide(velocity.y), ny), wide(0.5f)), wide(dt)), wide(out.y)));
        out.z = store(add(mul(mul(add(wide(velocity.z), nz), wide(0.5f)), wide(dt)), wide(out.z)));
        velocity = {store(nx), store(ny), store(nz)};
        time = store(sub(wide(time), wide(dt))); // 001C788E..001C789E
    }
#else
    const float speed = length3(velocity.x, velocity.y, velocity.z);
    out.x = 0.0f; out.y = 0.0f; out.z = 0.0f;
    if (speed == 0.0f)
        return;
    float dt = timeStep();
    // [CHOSEN, not recovered] Without a time step the loop below never ends: where it would be without drag. From BF2CE b12038def.
    if (!(dt > 0.0f))
    {
        if (time > 0.0f)
        {
            out.x = velocity.x * time;
            out.y = (velocity.y + m_gravity * time * 0.5f) * time;
            out.z = velocity.z * time;
        }
        return;
    }
    for (; time > 0.0f; time -= dt)
    {
        if (time < dt)
            dt = time;
        float dx = 0.0f, dy = 0.0f, dz = 0.0f;
        if (m_drag != 0.0f)
        {
            if (speed <= 200.0f)
            {
                dx = velocity.x * m_drag; dy = velocity.y * m_drag; dz = velocity.z * m_drag;
            }
            else
            {
                const float v = length3(velocity.x, velocity.y, velocity.z);
                dx = velocity.x * v * m_drag; dy = velocity.y * v * m_drag; dz = v * velocity.z * m_drag;
            }
            dx *= dt; dy *= dt; dz *= dt;
        }
        const float nx = (velocity.x - dx) + dt * 0.0f;
        const float ny = (velocity.y - dy) + m_gravity * dt;
        const float nz = (velocity.z - dz) + dt * 0.0f;
        out.x = (velocity.x + nx) * 0.5f * dt + out.x;
        out.y = (velocity.y + ny) * 0.5f * dt + out.y;
        out.z = (velocity.z + nz) * 0.5f * dt + out.z;
        velocity.x = nx; velocity.y = ny; velocity.z = nz;
    }
#endif
}

// ELF 0x1C7970. Drag-free ballistic elevation: the larger root of the trajectory equation.
bool Aimer::getStaticFiringDirection(Vec3& direction, Vec3& target) const
{
    target = m_relativePos;
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Real x=wide(m_relativePos.x),z=wide(m_relativePos.z);
    const float horizontal=store(rootFloat(x*x+z*z)); // ELF 001C79E1; SQRTF fallback 001C7B66
    const Real speedSquared=wide(m_speed)*wide(m_speed);
    Real b=-wide(horizontal);
    Real a=((wide(horizontal)*wide(horizontal))*-wide(m_gravity))/(speedSquared+speedSquared);
    const Real discriminant=b*b-(a*wide(4))*(a+wide(m_relativePos.y));
    if (wide(0)>discriminant) return false;
    // ELF 001C7B19/001C7B21: coefficients spill only on the unordered root arm.
    if (isNaN(discriminant)) { a=wide(store(a));b=wide(store(b)); }
    const Real root=rootFloat(discriminant); // ELF 001C7A52; SQRTF fallback 001C7B2A
    const float firstArgument=store((root-b)/(a+a));
    const float secondArgument=store((-b-root)/(a+a)); // ELF 001C7A8D, across the first call
    const float first=libAtanfStored(firstArgument); // ELF 001C7A90
    const Real second=libAtanf(secondArgument); // ELF 001C7AA0
    const float angle=store(second>wide(first) ? second : wide(first));
    const Real quotient=libCosf(angle)/wide(horizontal); // ELF 001C7AB6
    const float resultX=store(wide(m_relativePos.x)*quotient);
    const float savedQuotient=store(quotient); // ELF 001C7ACC
    const float resultY=libSinfStored(angle); // ELF 001C7AE0
    direction={resultX,resultY,store(wide(savedQuotient)*wide(m_relativePos.z))};
#else
    const float horizontal = std::sqrt(m_relativePos.x * m_relativePos.x + m_relativePos.z * m_relativePos.z);
    const float g = -m_gravity;
    const float speedSq = m_speed * m_speed;
    const float b = -horizontal;
    const float a = (horizontal * horizontal * g) / (speedSq + speedSq);
    const float disc = b * b - a * 4.0f * (a + m_relativePos.y);
    if (disc < 0.0f)
        return false;
    const float root = std::sqrt(disc);
    const float first = std::atan((root - b) / (a + a));
    float angle = std::atan((-b - root) / (a + a));
    if (angle <= first)
        angle = first;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    direction.x = m_relativePos.x * (c / horizontal);
    direction.y = s;
    direction.z = (c / horizontal) * m_relativePos.z;
#endif
    return true;
}

// ELF 0x1C7B80.
bool Aimer::getTurnPointForGrenade(const Vec3& direction, Vec3& point, float& time) const
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 001C7BA2..001C7C32: JAE refuses only ordered non-positive elevation.
    const Real up=wide(direction.y);
    if (quietGreaterEqual(wide(0),up))
        return false;
    const Real upward=up*wide(m_speed);
    const Real t=upward/-wide(m_gravity);
    time=store(t); // 001C7BD7 does not pop the live quotient.
    const Real y=(upward*wide(.5f))*t;
    const Real x=wide(direction.x)*t,z=wide(direction.z)*t;
    const Real speed=wide(m_speed); // 001C7C03 reloads after the time publication.
    point.x=store(x*speed);
    point.z=store(z*speed);
    point.y=store(y);
    return true;
#else
    const float up = direction.y;
    if (up > 0.0f)
    {
        const float t = (up * m_speed) / -m_gravity;
        time = t;
        point.x = direction.x * t * m_speed;
        point.z = direction.z * t * m_speed;
        point.y = up * m_speed * 0.5f * t;
    }
    return up > 0.0f;
#endif
}

// ELF 0x1C7C40. `accuracy` sets the iteration count (accuracy * 8 + 2); `highArc` starts from
// 3/8 pi (or halfway to 0.48 pi from the previous angle) and steps downwards. A zero speed (no
// projectile) aims 20 m above the target. The step (+0x64) is kept between calls; a search that
// did not bracket the target doubles it (at most 0.017) and fails once it is that large.
bool Aimer::getFiringDirection(double time, float accuracy, bool highArc, Vec3& direction, Vec3& target,
                               double* impactTime)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x1C7C40..0x1C8766, compared instruction by instruction. Every value the
    // image keeps on the x87 stack stays wide here; float and double stores are
    // where the image stores. getImpactTime (0x1C74C0) returns its loop value in
    // ST0, which 001C808D/001C809F compare before the float store.
    using namespace bf2x87;
    const Real one = wide(1.0f);
    const bool noSpeed = m_speed == 0.0f;                        // 001C7C92 FUCOMPI
    float relY = m_relativePos.y;
    if (noSpeed)
        relY = store(add(wide(relY), wide(20.0f)));              // 001C7CCD..001C7CD3
    // 001C7CD9..001C7CFF: the distance is not stored; it divides live.
    const Real distance = rootFloat(add(add(mul(wide(m_relativePos.x), wide(m_relativePos.x)),
        mul(wide(relY), wide(relY))), mul(wide(m_relativePos.z), wide(m_relativePos.z))));
    // 001C7D01..001C7D5F: ((tv.x*rd.x + tv.y*rd.y) + tv.z*rd.z) leaves the speed,
    // ((rd.y*sv.y + rd.x*sv.x) + rd.z*sv.z) is added to that difference.
    const Real approach = add(add(mul(wide(m_targetVelocity.x), wide(m_relativeDir.x)),
        mul(wide(m_targetVelocity.y), wide(m_relativeDir.y))), mul(wide(m_targetVelocity.z), wide(m_relativeDir.z)));
    const Real shooter = add(add(mul(wide(m_relativeDir.y), wide(m_shooterVelocity.y)),
        mul(wide(m_relativeDir.x), wide(m_shooterVelocity.x))), mul(wide(m_relativeDir.z), wide(m_shooterVelocity.z)));
    const Real closing = add(shooter, sub(wide(m_speed), approach));
    if (quietGreater(one, closing))
        return false;
    const Real estimate = div(distance, closing);                 // 001C7D6D
    if (quietGreater(wide(0.0f), estimate))                      // 001C7D6F..001C7D71: unordered continues
        return false;
    const double firstEstimate = storeDouble(estimate);          // 001C7D80 FSTP qword
    double impactAt = storeDouble(add(wide(time), wide(firstEstimate)));
    getPredictedTargetPosition(impactAt, target);
    // 001C7DA8..001C7DDF: the root stays live for the zero test; the float copy is the horizontal.
    Real horizontalWide = rootFloat(add(mul(wide(target.x), wide(target.x)), mul(wide(target.z), wide(target.z))));
    float horizontal = store(horizontalWide);
    if (horizontalWide == wide(0.0f))
        return false;
    float height = target.y;
    if (noSpeed)
        height = store(add(wide(height), wide(20.0f)));
    float angle;
    // [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, high-arc restart): a high arc
    // resumes from the previous solve's angle instead of pulling it halfway to 1.508 rad again.
    const bool resumeHighArc = highArc && !noSpeed && m_angle != 666.0f
                            && !quietGreater(wide(0.7853982f), wide(m_angle));
    // 001C7E07..001C7E23 / 001C86DC..001C8721: an unordered previous angle is not
    // below pi/4 and is not 666.
    if (highArc && quietGreater(wide(0.7853982f), wide(m_angle)))
        angle = 1.1780972f;
    else if (!noSpeed && m_angle != 666.0f)
        angle = m_angle;
    else
        angle = libAtan2fStored(height, horizontal); // ELF 001C870D
    {
        // 001C7E37..001C7E6A: zero and unordered steps have sign zero; the floor 0.0001
        // replaces only an ordered smaller magnitude.
        const float step = m_angleStep;
        const float sign = quietGreater(wide(step), wide(0.0f)) ? 1.0f
                         : ((step == 0.0f || isNaN(wide(step))) ? 0.0f : -1.0f);
        const float magnitude = std::fabs(step);
        const float floored = quietGreater(wide(0.0001f), wide(magnitude)) ? 0.0001f : magnitude;
        m_angleStep = store(mul(wide(floored), wide(sign)));
    }
    if (highArc && !noSpeed)
    {
        if (!resumeHighArc)   // [CHOSEN] retail fix: the retail image always pulls (001C7E87)
            angle = store(mul(add(wide(angle), wide(1.5079645f)), wide(0.5f)));  // 001C7E87..001C7E99
        if (quietGreater(wide(m_angleStep), wide(0.0f)))
            m_angleStep = -m_angleStep;
    }
    bool converged = false;
    int direction0 = 0;
    const bool dragNonZero = m_drag != 0.0f;                      // 001C7ED4..001C7EE0
    // 001C7EC3..001C7F13: accuracy*8 + 2 wide, truncated through FISTP qword; low 32 bits.
    const unsigned int iterations = static_cast<unsigned int>(static_cast<std::uint64_t>(
        integer<std::int64_t>(add(mul(wide(accuracy), wide(8.0f)), wide(2.0f)))));
    unsigned int iteration = 0;
    unsigned int convergedCount = 0;
    while (convergedCount < iterations)
    {
        // 001C7F50..001C8699: the horizontal unit vector; the square and its root and
        // reciprocal are wide, the first epsilon test reads the wide distance to one and
        // the second the float copy's magnitude.
        float hx = target.x, hy = 0.0f, hz = target.z;
        const Real squared = add(mul(wide(hz), wide(hz)), add(mul(wide(hy), wide(hy)), mul(wide(hx), wide(hx))));
        const Real epsilon = wide(1.1920929e-07f);
        if (!quietGreater(epsilon, bf2x87::abs(sub(squared, one))))
        {
            if (quietGreater(epsilon, wide(std::fabs(store(squared)))))
            {
                hx = 0.0f;
                hz = 0.0f;
            }
            else
            {
                const Real inverse = div(one, rootFloat(squared));
                hx = store(mul(wide(hx), inverse));
                hy = store(mul(wide(hy), inverse));
                hz = store(mul(inverse, wide(hz)));
            }
        }
        // 001C7FF9..001C806C: cosine's speed product spills before the velocity
        // projection; sine's product stays live through the addition.
        float speedProjection = store(mul(libCosf(angle), wide(m_speed))); // ELF 001C7FF9
        float horizontalSpeed = store(add(add(add(mul(wide(m_shooterVelocity.y), wide(hy)),
            mul(wide(m_shooterVelocity.x), wide(hx))), mul(wide(m_shooterVelocity.z), wide(hz))),
            wide(speedProjection)));
        float verticalSpeed = store(add(mul(libSinf(angle), wide(m_speed)), wide(m_shooterVelocity.y))); // ELF 001C8049
        if (horizontalSpeed <= 0.1f)                              // 001C805B..001C8072
            return false;
        // 001C8085..001C808B: the stored horizontal over the stored speed, live.
        Real t = dragNonZero ? wide(getImpactTime(horizontal, horizontalSpeed))
                             : div(wide(horizontal), wide(horizontalSpeed));
        if (quietGreater(t, wide(60.0f)))
        {
            // 001C8520..001C8609.
            angle = libAtan2fStored(height, horizontal); // ELF 001C8537
            m_angle = angle;
            speedProjection = store(mul(libCosf(angle), wide(m_speed))); // ELF 001C854E
            horizontalSpeed = store(add(add(add(mul(wide(m_shooterVelocity.y), wide(hy)),
                mul(wide(m_shooterVelocity.x), wide(hx))), mul(wide(m_shooterVelocity.z), wide(hz))),
                wide(speedProjection)));
            verticalSpeed = store(add(mul(libSinf(angle), wide(m_speed)), wide(m_shooterVelocity.y))); // ELF 001C859E
            getPredictedTargetPosition(storeDouble(add(wide(time), wide(firstEstimate))), target);
            horizontalWide = rootFloat(add(mul(wide(target.x), wide(target.x)), mul(wide(target.z), wide(target.z))));
            horizontal = store(horizontalWide);
            // 001C8603: here the live root is the dividend.
            t = dragNonZero ? wide(getImpactTime(horizontal, horizontalSpeed))
                            : div(horizontalWide, wide(horizontalSpeed));
        }
        if (quietGreater(t, wide(100.0f)))
            return false;
        Vec3 velocity;
        velocity.x = horizontalSpeed; velocity.y = verticalSpeed; velocity.z = 0.0f;
        Vec3 impact;
        impact.x = 0.0f; impact.y = 0.0f; impact.z = 0.0f;
        const float storedTime = store(t);                       // 001C80F7 / 001C8107
        getPredictedImpactPosition(velocity, storedTime, impact);
        const float impactHeight = impact.y;
        m_verticalExtreme = storeDouble(mul(wide(storedTime), wide(0.5f)));
        impactAt = storeDouble(add(wide(time), wide(storedTime)));
        getPredictedTargetPosition(impactAt, target);
        horizontalWide = rootFloat(add(mul(wide(target.x), wide(target.x)), mul(wide(target.z), wide(target.z))));
        horizontal = store(horizontalWide);
        height = target.y;
        if (noSpeed)
            height = store(add(wide(height), wide(20.0f)));
        if (m_grenade && !m_flag69)
            height = store(sub(wide(height), wide(1.3f)));
        // 001C81C0: FINITE receives the live root as double.
        if (!_finite(storeDouble(horizontalWide)) || !_finite(static_cast<double>(height)))
            return false;
        if (noSpeed)
        {
            converged = true;
            break;
        }
        if (iteration == iterations - 1)
            break;
        const float limit = WIERD_ANGLE_CONSTANT;
        if (!(height > impactHeight))                             // 001C8206 UCOMISS: unordered goes down
        {
            if (quietGreaterEqual(wide(-limit), wide(angle)))
                return false;
            if (direction0 == 0)
                direction0 = -1;
            else if (direction0 > 0)
                converged = true;
            if (converged)
                m_angleStep = store(mul(wide(0.5f), wide(m_angleStep)));
            // 001C84BD..001C84E2: the wide difference; an unordered one is kept.
            const Real next = sub(wide(angle), wide(m_angleStep));
            angle = quietGreater(wide(-limit), next) ? -limit : store(next);
        }
        else
        {
            if (quietGreaterEqual(wide(angle), wide(limit)))
                return false;
            if (direction0 == 0)
                direction0 = 1;
            else if (direction0 < 0)
                converged = true;
            if (converged)
                m_angleStep = store(mul(wide(0.5f), wide(m_angleStep)));
            // 001C8274..001C8297: the wide sum is compared, then stored.
            const Real next = add(wide(angle), wide(m_angleStep));
            angle = quietGreater(next, wide(limit)) ? limit : store(next);
        }
        ++iteration;
        if (iteration > 0x400)
            break;
        if (converged)
            ++convergedCount;
    }
    m_angle = angle;
    if (!converged)
    {
        // 001C8300..001C8346 / 001C8434..001C8441: the doubled step is limited by an
        // ordered comparison; an unordered or large step fails after the store.
        const float step = m_angleStep;
        const Real doubled = add(wide(step), wide(step));
        // [CHOSEN, not recovered] Retail fix: the limit applies to the magnitude; the retail image
        // limits only a positive step, so a high arc's negative step doubled without bound.
        m_angleStep = quietGreater(doubled, wide(0.017f)) ? 0.017f
                    : (quietGreater(wide(-0.017f), doubled) ? -0.017f : store(doubled));
        if (!quietGreater(wide(0.017f), wide(std::fabs(step))))
            return false;
    }
    // 001C8349..001C8409: the cosine quotient spills after the x product; z multiplies
    // the float quotient. The squared length takes the live sine and the unrounded z
    // product; root and reciprocal stay wide.
    const Real quotient = div(libCosf(angle), wide(horizontal)); // ELF 001C8352
    const float storedQuotient = store(quotient);
    const float directionX = store(mul(wide(target.x), quotient));
    const Real sine = libSinf(angle); // ELF 001C837E
    const Real directionZ = mul(wide(storedQuotient), wide(target.z));
    direction.x = directionX;
    direction.y = store(sine);
    direction.z = store(directionZ);
    const Real length = rootFloat(add(mul(directionZ, directionZ),
        add(mul(sine, sine), mul(wide(directionX), wide(directionX)))));
    if (quietGreater(wide(0.95f), length))
        return false;
    const Real inverse = div(one, length);
    direction.x = store(mul(wide(direction.x), inverse));
    direction.y = store(mul(wide(direction.y), inverse));
    direction.z = store(mul(inverse, wide(direction.z)));
    if (impactTime)
        *impactTime = impactAt;
    return true;
#else
    const bool noSpeed = m_speed == 0.0f;
    float relY = m_relativePos.y;
    if (noSpeed)
        relY += 20.0f;
    const float distance = length3(m_relativePos.x, relY, m_relativePos.z);
    const float closing = (m_speed - (m_targetVelocity.y * m_relativeDir.y + m_targetVelocity.x * m_relativeDir.x
                                      + m_targetVelocity.z * m_relativeDir.z))
                        + m_relativeDir.x * m_shooterVelocity.x + m_relativeDir.y * m_shooterVelocity.y
                        + m_relativeDir.z * m_shooterVelocity.z;
    if (closing < 1.0f)
        return false;
    const float firstEstimate = distance / closing;
    if (firstEstimate < 0.0f)
        return false;
    double impactAt = time + firstEstimate;
    getPredictedTargetPosition(impactAt, target);
    float horizontal = std::sqrt(target.z * target.z + target.x * target.x);
    if (horizontal == 0.0f)
        return false;
    float height = target.y;
    if (noSpeed)
        height += 20.0f;

    float angle;
    // [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, high-arc restart): a high arc
    // resumes from the previous solve's angle instead of pulling it halfway to 1.508 rad again.
    const bool resumeHighArc = highArc && !noSpeed && m_angle != 666.0f && m_angle >= 0.7853982f;
    if (!highArc || m_angle >= 0.7853982f)
    {
        if (!noSpeed)
        {
            angle = m_angle;
            if (angle != 666.0f)
                goto haveAngle;
        }
        angle = std::atan2(height, horizontal);
    }
    else
    {
        angle = 1.1780972f;
    }
haveAngle:
    {
        const float step = m_angleStep;
        const float sign = step > 0.0f ? 1.0f : (step >= 0.0f ? 0.0f : -1.0f);
        float magnitude = std::fabs(step);
        if (magnitude < 0.0001f)
            magnitude = 0.0001f;
        m_angleStep = magnitude * sign;
    }
    if (highArc && !noSpeed)
    {
        if (!resumeHighArc)   // [CHOSEN] retail fix: the retail image always pulls
            angle = (angle + 1.5079645f) * 0.5f;
        if (m_angleStep > 0.0f)
            m_angleStep = -m_angleStep;
    }

    bool converged = false;
    int direction0 = 0;                  // first step direction: +1 up, -1 down
    const float drag = m_drag;
    const unsigned int iterations = static_cast<unsigned int>(accuracy * 8.0f + 2.0f);
    unsigned int iteration = 0;
    unsigned int convergedCount = 0;
    while (convergedCount < iterations)
    {
        // horizontal unit direction to the predicted target
        float hx = target.x, hy = 0.0f, hz = target.z;
        const float hSq = hx * hx + 0.0f + hz * hz;
        if (std::fabs(hSq - 1.0f) >= 1.1920929e-07f)
        {
            if (std::fabs(hSq) < 1.1920929e-07f)
            {
                hx = 0.0f; hz = 0.0f;
            }
            else
            {
                const float inv = 1.0f / std::sqrt(hSq);
                hy = inv * 0.0f; hx = target.x * inv; hz = inv * target.z;
            }
        }
        float horizontalSpeed = m_shooterVelocity.z * hz + m_shooterVelocity.x * hx + m_shooterVelocity.y * hy
                              + std::cos(angle) * m_speed;
        float verticalSpeed = std::sin(angle) * m_speed + m_shooterVelocity.y;
        if (horizontalSpeed <= 0.1f)
            return false;
        float t = drag != 0.0f ? static_cast<float>(getImpactTime(horizontal, horizontalSpeed)) : horizontal / horizontalSpeed;
        if (t > 60.0f)
        {
            angle = std::atan2(height, horizontal);
            m_angle = angle;
            horizontalSpeed = m_shooterVelocity.z * hz + m_shooterVelocity.x * hx + m_shooterVelocity.y * hy
                            + std::cos(angle) * m_speed;
            verticalSpeed = std::sin(angle) * m_speed + m_shooterVelocity.y;
            getPredictedTargetPosition(time + firstEstimate, target);
            const float h = std::sqrt(target.z * target.z + target.x * target.x);
            t = drag != 0.0f ? static_cast<float>(getImpactTime(h, horizontalSpeed)) : h / horizontalSpeed;
        }
        if (t > 100.0f)
            return false;
        Vec3 velocity;
        velocity.x = horizontalSpeed; velocity.y = verticalSpeed; velocity.z = 0.0f;
        Vec3 impact;
        impact.x = 0.0f; impact.y = 0.0f; impact.z = 0.0f;
        getPredictedImpactPosition(velocity, t, impact);
        m_verticalExtreme = t * 0.5f;
        impactAt = time + t;
        getPredictedTargetPosition(impactAt, target);
        horizontal = std::sqrt(target.z * target.z + target.x * target.x);
        height = target.y;
        if (noSpeed)
            height += 20.0f;
        if (m_grenade && !m_flag69)
            height -= 1.3f;
        if (!_finite(static_cast<double>(horizontal)) || !_finite(static_cast<double>(height)))
            return false;
        if (noSpeed)
        {
            converged = true;
            break;
        }
        if (iteration == iterations - 1)
            break;
        if (height <= impact.y)
        {
            if (angle <= -WIERD_ANGLE_CONSTANT)
                return false;
            if (direction0 == 0)
                direction0 = -1;
            else if (direction0 > 0)
                converged = true;
            if (converged)
                m_angleStep *= 0.5f;
            const float next = angle - m_angleStep;
            angle = -WIERD_ANGLE_CONSTANT;
            if (-WIERD_ANGLE_CONSTANT <= next)
                angle = next;
        }
        else
        {
            if (WIERD_ANGLE_CONSTANT <= angle)
                return false;
            if (direction0 == 0)
                direction0 = 1;
            else if (direction0 < 0)
                converged = true;
            if (converged)
                m_angleStep *= 0.5f;
            angle += m_angleStep;
            if (WIERD_ANGLE_CONSTANT < angle)
                angle = WIERD_ANGLE_CONSTANT;
        }
        ++iteration;
        if (iteration > 0x400)
            break;
        if (converged)
            ++convergedCount;
    }
    m_angle = angle;
    if (!converged)
    {
        const float step = m_angleStep;
        float doubled = step + step;
        if (0.017f < step + step)
            doubled = 0.017f;
        else if (step + step < -0.017f)   // [CHOSEN] retail fix: limit the magnitude, not only a positive step
            doubled = -0.017f;
        m_angleStep = doubled;
        if (std::fabs(step) >= 0.017f)
            return false;
    }
    const float c = std::cos(angle) / horizontal;
    direction.x = target.x * c;
    direction.y = std::sin(angle);
    direction.z = c * target.z;
    const float len = length3(direction.x, direction.y, direction.z);
    if (len < 0.95f)
        return false;
    const float inv = 1.0f / len;
    direction.x *= inv; direction.y *= inv; direction.z = inv * direction.z;
    if (impactTime)
        *impactTime = impactAt;
    return true;
#endif
}

// ELF 0x1C8770. A grenade uses its fixed fuse time; a grenade without +0x69 aims 10% short.
void Aimer::getPredictedTargetPosition(double time, Vec3& out) const
{
    static float grenadeExplosionTime = 2.8f;   // ELF 0x4B7728 (.data)
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Real elapsed=wide(time)-wide(m_time);
    const float dt=store(m_grenade ? wide(grenadeExplosionTime) : elapsed);
    const Real x=wide(m_relativePos.x)+wide(m_targetVelocity.x)*wide(dt);
    out={store(x),store(wide(m_relativePos.y)+wide(m_targetVelocity.y)*wide(dt)),
         store(wide(dt)*wide(m_targetVelocity.z)+wide(m_relativePos.z))};
    if (m_grenade && !m_flag69) {
        // ELF 001C87E9 does not pop X; Y and Z reload the published float lanes.
        out.x=store(x-wide(m_relativePos.x)*wide(.1f));
        out.y=store(wide(out.y)-wide(m_relativePos.y)*wide(.1f));
        out.z=store(wide(out.z)-wide(m_relativePos.z)*wide(.1f));
    }
#else
    float dt = static_cast<float>(time - m_time);
    if (m_grenade)
        dt = grenadeExplosionTime;
    out.x = m_relativePos.x + m_targetVelocity.x * dt;
    out.y = m_relativePos.y + m_targetVelocity.y * dt;
    out.z = dt * m_targetVelocity.z + m_relativePos.z;
    if (m_grenade && !m_flag69)
    {
        out.x -= m_relativePos.x * 0.1f;
        out.y -= m_relativePos.y * 0.1f;
        out.z -= m_relativePos.z * 0.1f;
    }
#endif
}

// ELF 0x1C8850.
bool Aimer::getImpactPosition(Vec3& out, const Vec3& direction, float time) const
{
    if (time > 100.0f)     // 0x1C887A jbe: a NaN time integrates and returns true (0x1C88ED)
        return false;
    Vec3 velocity;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 001C8890..001C88DA: each product stays live through the velocity add.
    using namespace bf2x87;
    velocity.x = store(add(mul(wide(direction.x), wide(m_speed)), wide(m_shooterVelocity.x)));
    velocity.y = store(add(mul(wide(direction.y), wide(m_speed)), wide(m_shooterVelocity.y)));
    velocity.z = store(add(mul(wide(m_speed), wide(direction.z)), wide(m_shooterVelocity.z)));
#else
    velocity.x = direction.x * m_speed + m_shooterVelocity.x;
    velocity.y = direction.y * m_speed + m_shooterVelocity.y;
    velocity.z = m_speed * direction.z + m_shooterVelocity.z;
#endif
    getPredictedImpactPosition(velocity, time, out);
    return true;
}

// ELF 0x1C8900. Roots of a cubic in t built from the relative motion (the coefficients as the
// image computes them), then the root in [0, 100] whose impact lies closest to the target.
bool Aimer::getNearestImpactPoint(const Vec3& direction, Vec3& out, double& time) const
{
    std::vector<float> roots;
    const float vx = direction.x * m_speed + m_shooterVelocity.x;
    const float vy = direction.y * m_speed + m_shooterVelocity.y;
    const float vz = direction.z * m_speed + m_shooterVelocity.z;
    const float k = 1.0f / (1.0f - m_drag);
    const float ay = (vy * m_drag + m_gravity) * k;
    const float ax = (vx * m_drag + 0.0f) * k;
    const float az = k * (vz * m_drag + 0.0f);
    const float rx = vx - m_targetVelocity.x;
    const float ry = vy - m_targetVelocity.y;
    const float rz = vz - m_targetVelocity.z;
    const float c0 = -(rz * m_relativePos.z + m_relativePos.y * ry + m_relativePos.x * rx);
    const float c1 = (rz * rz + rx * rx + ry * ry)
                   - (m_relativePos.x * ax + m_relativePos.y * ay + m_relativePos.z * az);
    Polynom polynom(4);
    polynom[0] = c0 + c0;
    polynom[1] = c1 + c1;
    polynom[2] = (rz * az + rx * ax + ry * ay) * 3.0f;
    polynom[3] = az * az + ax * ax + ay * ay;
    polynom.findRoots(roots);
    if (roots.empty())
        return false;
    float best = 3.4028235e+38f;
    bool found = false;
    for (unsigned int i = 0; i < roots.size(); ++i)
    {
        const float r = roots[i];
        if (0.0f <= r && r <= 100.0f)
        {
            Vec3 impact;
            impact.x = 0.0f; impact.y = 0.0f; impact.z = 0.0f;
            getImpactPosition(impact, direction, r);
            const float t = roots[i];
            const float px = m_targetVelocity.x * t + m_relativePos.x;
            const float py = m_targetVelocity.y * t + m_relativePos.y;
            const float pz = t * m_targetVelocity.z + m_relativePos.z;
            const float dx = px - impact.x, dy = py - impact.y, dz = pz - impact.z;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < best)
            {
                time = t;
                out = impact;
                found = true;
                best = d2;
            }
        }
    }
    return found;
}

// ELF 0x1C8E90.
double Aimer::getVerticalExtreme() const
{
    return m_verticalExtreme;
}

} // namespace ai
} // namespace hfe
} // namespace dice

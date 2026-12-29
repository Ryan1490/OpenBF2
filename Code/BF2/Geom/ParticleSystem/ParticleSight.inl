// [CHOSEN, not recovered] docs/retail-fixes.md, "The trail of what comes from behind". Included inside the manager's anonymous namespace.
//
// An effect that is out of sight makes nothing new. The original game asks the box of the smoke that is there already, and waits for 60 pictures: 2 s at 30 a second, 0.4 s at 144.
// A missile from behind leaves its first smoke behind, so nothing of its trail was in the picture before that smoke had gone. Here the place of the source counts as well, the time is one
// second whatever the frame rate, and what travels fast makes its smoke all the way: it then hangs where the missile has been, curves included.
//
// The fields of the instances that held the number of a picture (+0x124, for a trail +0x120) hold this clock.

struct PsmSight
{
    unsigned int now;                   // thousandths of a second of the effects. A source that began out of reach has 0 in its field: long ago
    float rest;                         // of a thousandth
    float step;                         // seconds of this update
    float reach;                        // as far as effects are drawn
    Vec3 eye;
    Frustum frustum;          // of the view as this update finds it, with that reach
};
static PsmSight g_psmSight = { 100000u, 0.0f, 0.0f, 0.0f };

const unsigned int PsmSightTime = 1000u;
const float PsmTravelSpeed = 20.0f;     // metres a second

static unsigned int psmSightNow() { return g_psmSight.now; }

static void psmSightBegin(ParticleSystemManager* manager, dx9rend::IRenderView* view, float dt)
{
    PsmSight& sight = g_psmSight;
    const float passed = (dt > 0.0f ? dt : 0.0f) * 1000.0f + sight.rest;
    const unsigned int whole = static_cast<unsigned int>(passed);
    sight.now += whole;
    sight.rest = passed - static_cast<float>(whole);
    sight.step = dt;
    sight.reach = manager->m_effectiveViewDistance;
    const float farPlane = view->getFarPlane();
    view->setFarPlane(sight.reach);
    sight.frustum = *view->getFrustumPtr();
    view->setFarPlane(farPlane);
    const float* const matrix = view->getViewMatrixPtr()->m;
    sight.eye.x = matrix[12];
    sight.eye.y = matrix[13];
    sight.eye.z = matrix[14];
}

// OPENBF2_EFFECTS_2005=1, for tests: what this file corrects is as it was, to film one beside the other.
static bool psmAsIn2005()
{
    static const bool on = [] { const char* const word = std::getenv("OPENBF2_EFFECTS_2005"); return word && *word == '1'; }();
    return on;
}

// docs/retail-fixes.md, "Sparks that move in every picture". Particles go on in steps of a hundredth of a second; `left` is the time after the last one, and the picture shows where they are by now.
static void psmBetweenSteps(float* drawn, const float* place, const float* speed, float left)
{
    for (int k = 0; k < 3; ++k) drawn[k] = place[k] + speed[k] * left;
}
static bool psmHasBetween(float left) { return left > 0.0f && left < 0.0101f && !psmAsIn2005(); }

// docs/retail-fixes.md, "An animation that plays once": how many pictures a second. `life`: of this particle, `usual`: for as long as its template says.
static float psmPicturesASecond(bool once, unsigned int pictures, float life, float usual)
{
    return once && life > 0.0f && !psmAsIn2005() ? static_cast<float>(pictures) / life : usual;
}

// docs/retail-fixes.md, "What an effect throws goes through the ground". A particle collides with the plane that there was when it was born: a source keeps ten, one for each third of a
// second. Before the first of them the original has the plane at height 0; here it is the one that the source is given before it has kept any.
static void psmFloorFromTheStart(float* kept, const float* given, unsigned int last, unsigned int next)
{
    if (last || next || psmAsIn2005())
        return;
    for (int i = 0; i < 10; ++i) ::memcpy(kept + 4 * i, given, 16);
}

// Whether a source makes nothing for now. `at` and `from`: where it is and where it was before this update. `local`: its smoke moves with it.
static bool psmOutOfSight(unsigned int& seen, unsigned char& visible, unsigned char& before, const Vec3& at, const Vec3& from, bool local)
{
    const PsmSight& sight = g_psmSight;
    if (seen + PsmSightTime >= sight.now)
        return false;
    const float x = at.x - sight.eye.x, y = at.y - sight.eye.y, z = at.z - sight.eye.z;
    if (!psmAsIn2005() && x * x + y * y + z * z < sight.reach * sight.reach)
    {
        const float dx = at.x - from.x, dy = at.y - from.y, dz = at.z - from.z, way = PsmTravelSpeed * sight.step;
        const bool travels = !local && sight.step > 0.0f && dx * dx + dy * dy + dz * dz > way * way;
        if (travels || rendmath::frustumInside(sight.frustum, at, 2.0f))
        {
            seen = sight.now;
            visible = 1;
            return false;
        }
    }
    before = visible;
    visible = 0;
    return true;
}

// OPENBF2_EFFECTS_TRACE=1: a line a second in the output of errors, for tests. The times are those of the processor, of one picture.
struct PsmTally { unsigned int refused, most, due, pictures; double moving, drawing; };
static PsmTally g_psmTally = { 0u, 0u, 0u, 0u, 0.0, 0.0 };

static bool psmTraced()
{
    static const bool on = [] { const char* const word = std::getenv("OPENBF2_EFFECTS_TRACE"); return word && *word == '1'; }();
    return on;
}

struct PsmClock
{
    double& into;
    std::chrono::steady_clock::time_point from;
    explicit PsmClock(double& sum) : into(sum) { if (psmTraced()) from = std::chrono::steady_clock::now(); }
    ~PsmClock() { if (psmTraced()) into += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); }
};

// A particle that was asked for. None is left in the pool: the effect goes without.
template<class T> static T* psmCounted(T* particle)
{
    if (!particle) ++g_psmTally.refused;
    return particle;
}

static void psmSightEnd(ParticleSystemManager* manager)
{
    const unsigned int live = manager->m_type0LiveCount + manager->m_type4LiveCount;
    particles::live().store(static_cast<int>(live), std::memory_order_relaxed);
    if (!psmTraced())
        return;
    ++g_psmTally.pictures;
    if (live > g_psmTally.most) g_psmTally.most = live;
    if (g_psmSight.now < g_psmTally.due)
        return;
    std::fprintf(stderr, "effects: %u s, sprites %u of %d, flat ones %u of %d, at most %u, refused %u, sources %u, moved in %.3f ms, drawn in %.3f ms\n", g_psmSight.now / 1000u,
                 manager->m_type0LiveCount, manager->m_type0PoolCount, manager->m_type4LiveCount, manager->m_type4PoolCount, g_psmTally.most, g_psmTally.refused,
                 static_cast<unsigned int>(manager->m_instances.size()), g_psmTally.moving / g_psmTally.pictures, g_psmTally.drawing / g_psmTally.pictures);
    g_psmTally.refused = g_psmTally.most = g_psmTally.pictures = 0u;
    g_psmTally.moving = g_psmTally.drawing = 0.0;
    g_psmTally.due = g_psmSight.now + 1000u;
}

// The longest that a particle of this template lives. What a source has missed longer ago than that would be gone: the original game made it all the same and let it die, step by step, in
// one picture. A column of smoke that one had turned away from for a minute took milliseconds.
static float psmLongestLife(IParticleSystemTemplate* system)
{
    return system->getTimeToLive() + static_cast<float>(::fabs(system->getRandomTimeToLive())) + 0.02f;
}

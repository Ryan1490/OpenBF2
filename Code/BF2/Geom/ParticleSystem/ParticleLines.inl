// [CHOSEN, not recovered] docs/effects.md. What the fx. lines of a mod do to sprites (RendMisc/EffectLines.h), for every renderer: how many are born and where, what pulls at them, how
// they look over their life and what follows them. Included inside the manager's anonymous namespace, before the instances; ParticleLinesBirth.inl after them.

static IParticleSystemTemplate* psmLookupParticleTemplate(unsigned short id);        // ParticleRendererGpu.inl
static const EffectLines* psmLinesById(unsigned int id);

struct PsmLinesOf
{
    bool               asked;
    const EffectLines* lines;
    float              left[EffectLines::kChains];      // of the effects that may follow in this second
};
static PsmLinesOf   g_psmLines[0x800];                  // by the number of the template
static std::string  g_psmNames[0x800];
static int          g_psmTypes[0x800];                  // 0: sprites
static unsigned int g_psmLinesVersion = 0xFFFFFFFFu;
static bool         g_psmAnyLines = false;
static std::vector<EffectChain> g_psmChains;            // of this update

// The ground under the source that made something last, of each template with fx.groundColor. A shell that falls on grass while the dust of another one still hangs over earth: that dust
// goes over to the new colour in a second or two, and does not jump.
struct PsmGround { float is[3], to[3]; unsigned int taken; bool known; };
static PsmGround g_psmGround[0x800];
static std::vector<unsigned int> g_psmGrounds;          // those that are known

// ---- fx.when
static unsigned int g_psmStates = 0u;                   // EffectLines::State of this picture, of the level
static float g_psmRain = 0.0f, g_psmWet = 0.0f;         // 0 to 1

static void psmLookAround()
{
    float rain = 0.0f, snow = 0.0f, wet = 0.0f;
    const bool falls = weatherfx::fallsHere(rain, snow, wet);
    g_psmRain = rain;
    g_psmWet = (std::max)(rain, wet);
    if (falls)
        g_psmStates = (rain > 0.05f ? EffectLines::Rain : 0u) | (snow > 0.05f ? EffectLines::Snow : 0u) | (rain > 0.05f || snow > 0.05f || wet > 0.25f ? EffectLines::Wet : EffectLines::Dry);
    else
        g_psmStates = EffectLines::Dry;
    const Vec3& sun = g_LightManager->getEffectSunColor();
    g_psmStates |= 0.3f * sun.x + 0.59f * sun.y + 0.11f * sun.z < 0.25f ? EffectLines::Night : EffectLines::Day;
}

// The ground there, or the water over it.
static float psmFloor(const Vec3& place, bool& water)
{
    world::IHeightmapCluster* const land = reinterpret_cast<world::IHeightmapCluster*>(reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_heightmapCluster);
    const float ground = land ? static_cast<float>(land->getHeightInWorldCoords(place.x, place.z)) : -1.0e6f, level = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(0x1BC));
    water = level > ground;
    return water ? level : ground;
}

// ---- fx.beam and fx.fromRay. The game looks along that line, for it knows what stands there.
static Vec3 g_psmRayEnd;                                // of the source whose sprites are made just now, with fx.fromRay

static bool psmRay(void* self, float reach, Vec3& way)  // `way`: as far as it is free. False: it meets nothing
{
    const Vec3 asked = psmInstanceA<IParticleSystemTemplate*>(self, 0x2C)->getEmitDirection();
    const float* const m = psmInstanceA<Mat4>(self, 0x74).m;
    way = Vec3{ asked.x * m[0] + asked.y * m[4] + asked.z * m[8], asked.x * m[1] + asked.y * m[5] + asked.z * m[9], asked.x * m[2] + asked.y * m[6] + asked.z * m[10] };
    const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    if (!(length > 0.0001f))
        return false;
    const float times = reach / length;
    way = Vec3{ way.x * times, way.y * times, way.z * times };
    EffectRay ray = { self, psmInstanceA<Vec3>(self, 0xB4), way, 1.0f };
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectRayEvent, &ray, 0.0f);
    way = Vec3{ way.x * ray.free, way.y * ray.free, way.z * ray.free };
    return ray.free < 1.0f;
}

static bool psmIsBeam(void* self)
{
    const EffectLines* const lines = psmLinesById(psmDescriptor0<unsigned short>(psmInstanceA<void*>(self, 0x2C), 4));
    return lines && lines->beam > 0.0f;
}

static bool psmHolds(const EffectLines& lines, void* self)
{
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    bool water = false;
    if (lines.haze > 0.0f && !cardparticles::ready())               // the other renderers would show it
        return false;
    if (lines.fromGround > 0.0f)
    {
        const float high = source.y - psmFloor(source, water);
        if (high > lines.fromGround || high < -1.0f)                // under a bridge or in a cellar there is no ground of that kind
            return false;
    }
    else if (lines.whens > 0)
        water = particlePositionIsUnderwater(source);
    const unsigned int states = g_psmStates | (water ? EffectLines::Water : EffectLines::Air);
    for (int i = 0; i < lines.whens; ++i)
        if (!(lines.when[i] & states))
            return false;
    if (lines.fromRay > 0.0f)
    {
        Vec3 way;
        if (!psmRay(self, lines.fromRay, way))
            return false;
        g_psmRayEnd = Vec3{ source.x + way.x, source.y + way.y, source.z + way.z };
    }
    return true;
}

// ---- fx.drive: of the source whose particles are made just now
struct PsmDriven { float times[5]; };                   // EffectLines::Driven
static PsmDriven g_psmDriven = { { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f } };

static void psmDrive(const EffectLines* lines, void* self)
{
    for (float& one : g_psmDriven.times) one = 1.0f;
    for (int i = 0; lines && i < lines->drives; ++i)
    {
        const EffectLines::Drive& drive = lines->drive[i];
        const Vec3& at = psmInstanceA<Vec3>(self, 0xB4);
        float is = 0.0f;
        if (drive.by == EffectLines::BySpeed)
        {
            const Vec3& from = psmInstanceA<Vec3>(self, 0xC0);
            const float x = at.x - from.x, y = at.y - from.y, z = at.z - from.z;
            is = g_psmSight.step > 0.0f ? std::sqrt(x * x + y * y + z * z) / g_psmSight.step : 0.0f;
        }
        else if (drive.by == EffectLines::ByHeight)
        {
            bool water = false;
            is = at.y - psmFloor(at, water);
        }
        else if (drive.by == EffectLines::ByWind)
        {
            ParticleSystemManager* const manager = reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager);
            const Vec3 wind = manager->m_windEnabled && manager->m_windManager ? reinterpret_cast<world::WindManager*>(manager->m_windManager)->getWind(at) : Vec3{ 0.0f, 0.0f, 0.0f };
            is = std::sqrt(wind.x * wind.x + wind.y * wind.y + wind.z * wind.z);
        }
        else if (drive.by >= EffectLines::ByEngine)
        {
            EffectDriveAsk ask = { self, drive.by, 0.0f };
            ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectDriveEvent, &ask, 0.0f);
            is = ask.is;
        }
        else
            is = drive.by == EffectLines::ByRain ? g_psmRain : g_psmWet;
        const float share = (std::min)((std::max)((is - drive.from) / (drive.to - drive.from), 0.0f), 1.0f);
        g_psmDriven.times[drive.what] *= drive.least + (drive.most - drive.least) * share;
    }
}

// True when the mod says something else than before.
static bool psmLinesBegin(float dt)
{
    bool changed = false;
    psmLookAround();
    EffectLinesAsk ask;
    ask.version = g_psmLinesVersion;
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectLinesEvent, &ask, 0.0f);
    if (ask.version != g_psmLinesVersion)
    {
        changed = true;
        g_psmLinesVersion = ask.version;
        g_psmAnyLines = false;
        for (PsmLinesOf& one : g_psmLines) one.asked = false;
        cardparticles::forget();
    }
    const float share = (std::min)(dt * 1.5f, 1.0f);
    for (const unsigned int id : g_psmGrounds)
        for (int k = 0; k < 3; ++k) g_psmGround[id].is[k] += (g_psmGround[id].to[k] - g_psmGround[id].is[k]) * share;
    for (PsmLinesOf& one : g_psmLines)
        if (g_psmAnyLines && one.asked && one.lines)
            for (int i = 0; i < one.lines->chains; ++i)
                one.left[i] = (std::min)(one.left[i] + one.lines->chain[i].many * dt, one.lines->chain[i].many);
    return changed;
}

// Of the template with this number; 0: the mod says nothing more about it than the game of 2005 knows.
static const EffectLines* psmLinesById(unsigned int id)
{
    PsmLinesOf& one = g_psmLines[id & 0x7FFu];
    if (!one.asked)
    {
        one.asked = true;
        EffectLinesAsk ask;
        ask.name = g_psmNames[id & 0x7FFu].c_str();
        ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectLinesEvent, &ask, 0.0f);
        one.lines = ask.lines;
        if (one.lines)
        {
            g_psmAnyLines = true;
            for (int i = 0; i < one.lines->chains; ++i) one.left[i] = (std::max)(one.lines->chain[i].many, 1.0f);
        }
    }
    return one.lines;
}
static const EffectLines* psmLinesOf(void* descriptor) { return psmLinesById(psmDescriptor0<unsigned short>(descriptor, 4)); }

// How many more an instance has to have room for than emitFrequency asks for.
static int psmMoreRoom(void* descriptor, float life)
{
    const EffectLines* const lines = psmLinesOf(descriptor);
    if (!lines)
        return 0;
    float more = lines->perMetre * 60.0f * life;
    for (int i = 0; i < lines->bursts; ++i) more += static_cast<float>(lines->burst[i].many);
    if (lines->beam > 0.0f) more += 2.0f;
    return static_cast<int>((std::min)(more, 8000.0f));
}

static float psmChance()                                // 0 to 1, without the dice of the original, whose order it would change
{
    static unsigned int seed = 0x2545F491u;
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return static_cast<float>(seed >> 8) * (1.0f / 16777216.0f);
}

static void psmFollow(void* descriptor, EffectLines::Moment when, const float* at, const float* up)
{
    const unsigned int id = psmDescriptor0<unsigned short>(descriptor, 4) & 0x7FFu;
    const EffectLines* const lines = psmLinesById(id);
    if (!lines)
        return;
    for (int i = 0; i < lines->chains; ++i)
    {
        const EffectLines::Chain& chain = lines->chain[i];
        if (chain.when != when || g_psmChains.size() >= 128 || (chain.chance < 1.0f && psmChance() >= chain.chance))
            continue;
        if (chain.many > 0.0f)
        {
            if (g_psmLines[id].left[i] < 1.0f) continue;
            g_psmLines[id].left[i] -= 1.0f;
        }
        const EffectChain one = { chain.effect, { at[0], at[1], at[2] }, { up[0], up[1], up[2] } };
        g_psmChains.push_back(one);
    }
}

static void psmTailsEnd();
static void psmLinesEnd()                               // the game makes them when this update is over
{
    psmTailsEnd();
    for (EffectChain& one : g_psmChains)
        ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectChainEvent, &one, 0.0f);
    g_psmChains.clear();
}

// ---- how they look. `parameters`: the seven Vec4 that the shader has of a template: size in [3], colours from [8] and [12], their blend from [16], the graphs of what covers from [20]
// and of the size from [24].
static void psmHotColour(float degrees, float* colour)
{
    const float t = (std::max)(degrees, 500.0f) * 0.01f;
    colour[0] = 1.0f;
    colour[1] = t < 66.0f ? 0.39008157f * std::log(t) - 0.63184144f : 1.1298909f * std::pow(t - 60.0f, -0.0755148f);
    colour[2] = t <= 19.0f ? 0.0f : t < 66.0f ? 0.54320678f * std::log(t - 10.0f) - 1.19625408f : 1.0f;
    if (t >= 66.0f) colour[0] = 1.2929362f * std::pow(t - 60.0f, -0.1332047f);
    const float bright = (std::min)((std::max)(std::pow(degrees / 1900.0f, 3.0f), 0.03f), 6.0f);
    for (int i = 0; i < 3; ++i) colour[i] = (std::min)((std::max)(colour[i], 0.0f), 1.0f) * bright;
}

static void psmTakeGround(const EffectLines& lines, void* self)
{
    if (lines.groundColour <= 0.0f)
        return;
    void* const descriptor = psmInstanceA<void*>(self, 0x2C);
    const unsigned int id = psmDescriptor0<unsigned short>(descriptor, 4) & 0x7FFu;
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    PsmGround& ground = g_psmGround[id];
    if (!groundcolour::at(source.x, source.z, ground.to))
        return;
    if (!ground.known || psmSightNow() - ground.taken > 1000.0f * psmLongestLife(reinterpret_cast<IParticleSystemTemplate*>(descriptor)))
        ::memcpy(ground.is, ground.to, sizeof(ground.is));          // nothing of it is left in the air
    if (!ground.known) g_psmGrounds.push_back(id);
    ground.known = true;
    ground.taken = psmSightNow();
}

static void psmGroundOn(const EffectLines& lines, unsigned int id, float* colour)
{
    if (lines.groundColour <= 0.0f || !g_psmGround[id & 0x7FFu].known)
        return;
    const float bright = 2.0f * (0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2]);
    for (int k = 0; k < 3; ++k) colour[k] += (g_psmGround[id & 0x7FFu].is[k] * bright - colour[k]) * lines.groundColour;
}

static void psmLook(float* parameters, void* descriptor)
{
    const EffectLines* const lines = psmLinesOf(descriptor);
    if (!lines)
        return;
    if (lines->sizePoints > 0 || lines->beam > 0.0f)    // the size comes with each picture: psmLookOf; the corners of a beam are in the world already
        parameters[24] = parameters[25] = parameters[26] = parameters[27] = 0.0f;
    if (lines->opacityPoints > 0)
    {
        parameters[20] = parameters[21] = parameters[22] = 0.0f;
        parameters[23] = 1.0f;
    }
    if (lines->hot[0] > 0.0f)
    {
        psmHotColour(lines->hot[0], parameters + 8);
        psmHotColour(lines->hot[1], parameters + 12);
        parameters[16] = parameters[17] = parameters[19] = 0.0f;
        parameters[18] = 1.0f;
    }
    const unsigned int id = psmDescriptor0<unsigned short>(descriptor, 4);
    psmGroundOn(*lines, id, parameters + 8);
    psmGroundOn(*lines, id, parameters + 12);
}

// ---- fx.scale. A source has that of the effect it belongs to; its sprites carry it on, in 4096ths, where the game has nothing (+0x92). 0: as large as they are.
static std::unordered_map<const void*, float> g_psmScales;
static const void* g_psmScaledLast = 0;                 // the one that was asked for last, as each of its particles asks
static float g_psmScaledIs = 1.0f;

static void psmTakeScale(const void* instance)
{
    EffectScaleAsk ask;
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectScaleEvent, &ask, 0.0f);
    g_psmScaledLast = 0;
    if (ask.scale != 1.0f && ask.scale > 0.0f) g_psmScales[instance] = (std::min)(ask.scale, 15.0f);
    else if (!g_psmScales.empty()) g_psmScales.erase(instance);
}

static void psmDropScale(const void* instance)
{
    g_psmScaledLast = 0;
    if (!g_psmScales.empty()) g_psmScales.erase(instance);
}

static float psmScaleOf(const void* instance)
{
    if (g_psmScales.empty())
        return 1.0f;
    if (instance != g_psmScaledLast)
    {
        const std::unordered_map<const void*, float>::const_iterator one = g_psmScales.find(instance);
        g_psmScaledLast = instance;
        g_psmScaledIs = one == g_psmScales.end() ? 1.0f : one->second;
    }
    return g_psmScaledIs;
}

// Models, trails, flat sprites and sources of sources have no number for that: it goes by the particle here. One that is born as large as it is takes away what the one before it at that
// place in the pool has left.
static std::unordered_map<const void*, float> g_psmPieceScales;
static float psmPieceScale(const void* particle)
{
    const std::unordered_map<const void*, float>::const_iterator one = g_psmPieceScales.empty() ? g_psmPieceScales.end() : g_psmPieceScales.find(particle);
    return one == g_psmPieceScales.end() ? 1.0f : one->second;
}
// What is born: its place within its source, how fast it goes, how long it lives. Before the place is turned into the world.
static float psmScaleBirth(const void* self, const void* particle, float* place, float& speed, float& life, float& once, const float& age, float& share)
{
    const float scale = psmScaleOf(self);
    if (scale == 1.0f)
    {
        if (!g_psmPieceScales.empty()) g_psmPieceScales.erase(particle);
        return 1.0f;
    }
    g_psmPieceScales[particle] = scale;
    const float faster = std::sqrt(scale);
    for (int k = 0; k < 3; ++k) place[k] *= scale;
    speed *= faster;
    life *= faster;
    once /= faster;
    share = age * once;
    return scale;
}
static void psmGiveScale(const void* from, const void* to)      // a source to one that it has made
{
    const float scale = psmScaleOf(from);
    g_psmScaledLast = 0;
    if (scale != 1.0f) g_psmScales[to] = scale;
}
// The air takes its speed away over a length: what is so many times as large comes so many times as far.
static float psmThinAir(const void* self, float drag)
{
    const float scale = psmScaleOf(self);
    return scale == 1.0f ? drag : drag / scale;
}

// Whether something is to be added to its size, and taken from what it covers: by curves and by fx.scale.
static bool psmLookOf(const unsigned char* particle, float t, float& larger, float& covers)
{
    const unsigned int id = *reinterpret_cast<const unsigned short*>(particle + 4), scale = *reinterpret_cast<const unsigned short*>(particle + 0x92);
    const EffectLines* const lines = g_psmAnyLines ? psmLinesById(id) : 0;
    const bool curves = lines && (lines->sizePoints > 0 || lines->opacityPoints > 0);
    if (scale)
    {
        const float* const look = &psmDescriptor0<float>(psmLookupParticleTemplate(static_cast<unsigned short>(id)), 0x13C);
        const float share = lines && lines->sizePoints > 0 ? effectCurve(lines->sizeCurve, lines->sizePoints, t)
                                                           : (std::min)(((look[24] * t + look[25]) * t + look[26]) * t + look[27], 1.0f);
        larger = (static_cast<float>(scale) * (1.0f / 4096.0f) - 1.0f) * (share * look[3] + *reinterpret_cast<const float*>(particle + 0x28));
    }
    if (!curves)
        return scale != 0;
    larger += lines->sizePoints > 0 ? effectCurve(lines->sizeCurve, lines->sizePoints, t) * static_cast<IParticleSpriteSystemTemplate*>(psmLookupParticleTemplate(static_cast<unsigned short>(id)))->getParticleMaxSize() : 0.0f;
    covers = lines->opacityPoints > 0 ? effectCurve(lines->opacityCurve, lines->opacityPoints, t) : 1.0f;
    return true;
}

// ---- fx.walls: none goes through a wall. One that grows into a wall moves away from it, and none is much larger than the place it is in: so they fill a room, and one that leaves by a window
// is as large as the others soon after. `first`: from this one on, those that were born just now; they are never seen as large as they would be in the open.
// How far it can go that way, 1: all of it. One look at what stands there, and not more than so many in one picture: beyond that nothing is in its way.
static float psmFreeWay(void* self, const Vec3& from, const Vec3& way)
{
    static unsigned int s_picture = 0;
    static int          s_left = 0;
    if (s_picture != psmSightNow()) { s_picture = psmSightNow(); s_left = 240; }
    if (s_left <= 0)
        return 1.0f;
    --s_left;
    EffectRay ray = { self, from, way, 1.0f };
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectRayEvent, &ray, 0.0f);
    return ray.free;
}

// How large one is without the curves of its lines and without its scale, metres.
static float psmPlainSize(const EffectLines& lines, void* descriptor, const unsigned char* particle)
{
    const float* const look = &psmDescriptor0<float>(descriptor, 0x13C);
    const float t = *reinterpret_cast<const float*>(particle + 0x24);
    const float share = lines.sizePoints > 0 ? effectCurve(lines.sizeCurve, lines.sizePoints, t) : (std::min)(((look[24] * t + look[25]) * t + look[26]) * t + look[27], 1.0f);
    return share * look[3] + *reinterpret_cast<const float*>(particle + 0x28);
}

// The room is in the making, for some pictures. What is thrown would be through the ceiling by then, and smoke as well, which stands there as large as in the open: one look up and one down say how
// high the room is. A look for each one that is swift.
static void psmKeepMeanwhile(const EffectLines& lines, void* self, float dt, unsigned int first)
{
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    float** const list = psmInstanceA<float**>(self, 0x24);
    void* const descriptor = psmInstanceA<void*>(self, 0x2C);
    // What bursts on a floor is as often as not a finger's breadth below it, and one near a ceiling must not begin over it.
    const Vec3  hand = { source.x, source.y + 0.1f, source.z };
    const float clear = psmFreeWay(self, hand, Vec3{ 0.0f, 0.4f, 0.0f });
    const Vec3  above = { source.x, hand.y + (clear < 1.0f ? (std::max)(0.4f * clear - 0.1f, 0.0f) : 0.3f), source.z };
    const float kFar = 8.0f, up = psmFreeWay(self, above, Vec3{ 0.0f, kFar, 0.0f }), whole = psmScaleOf(self);
    const bool  roofed = up < 1.0f;
    const float ceiling = above.y + kFar * up, high = roofed ? kFar * (up + psmFreeWay(self, above, Vec3{ 0.0f, -kFar, 0.0f })) : 0.0f;
    for (unsigned int i = first; list[i]; ++i)
    {
        float* const at = list[i] + 18;
        float* const speed = list[i] + 24;
        // They go on in steps of a hundredth of a second, one of which may be left from the picture before.
        const float time = dt > 0.0f ? dt + 0.011f : 0.0f;
        if (roofed)
        {
            unsigned char* const particle = reinterpret_cast<unsigned char*>(list[i]);
            unsigned short& scale = *reinterpret_cast<unsigned short*>(particle + 0x92);
            const float size = psmPlainSize(lines, descriptor, particle), is = scale ? scale * (1.0f / 4096.0f) : 1.0f;
            const float most = (std::min)(size * whole, 0.65f * high), room = (std::min)(0.8f * most, 0.5f * high);
            if (size * whole > 0.1f && most / size < is)
                scale = static_cast<unsigned short>((std::min)((std::max)(most / size, 0.05f) * 4096.0f, 65535.0f));
            at[1] = (std::min)(at[1], ceiling - (std::max)(room, 0.03f));
            if (speed[1] > 0.0f && at[1] + speed[1] * time > ceiling - 0.03f)
                speed[1] *= -0.1f;
        }
        if (speed[0] * speed[0] + speed[1] * speed[1] + speed[2] * speed[2] < 16.0f)
            continue;
        if (!(dt > 0.0f))                               // just born
        {
            const Vec3  out = { at[0] - above.x, at[1] - above.y, at[2] - above.z };
            const float free = psmFreeWay(self, above, out);
            if (free < 1.0f)
                for (int axis = 0; axis < 3; ++axis) at[axis] = (&above.x)[axis] + (&out.x)[axis] * 0.9f * free;
            continue;
        }
        const Vec3 way = { time * speed[0], time * speed[1], time * speed[2] };
        if (psmFreeWay(self, Vec3{ at[0], at[1], at[2] }, way) < 1.0f)
            for (int axis = 0; axis < 3; ++axis) speed[axis] *= -0.2f;
    }
}

static void psmKeepIn(const EffectLines& lines, void* self, float dt, unsigned int first = 0)
{
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    float** const list = psmInstanceA<float**>(self, 0x24);
    void* const descriptor = psmInstanceA<void*>(self, 0x2C);
    if (!list[0] || psmDescriptor0<unsigned char>(descriptor, 0x21D))                   // it moves with its source
        return;
    const bool born = first > 0 || dt <= 0.0f;
    EffectRoomAsk ask = { { source.x, source.y, source.z }, lines.walls, 0, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, false };
    ::dice::hfe::eventManager->postEvent(static_cast<EventCategory>(11), kEffectRoomEvent, &ask, 0.0f);
    if (!ask.texels)
    {
        if (ask.making) psmKeepMeanwhile(lines, self, dt, first);
        return;
    }
    const world::smoke::Cells cells = { ask.texels, Vec3{ ask.low[0], ask.low[1], ask.low[2] }, 1.0f };
    const float whole = psmScaleOf(self), push = born ? 100.0f : 6.0f * dt;
    const Vec3 above = { ask.inside[0], ask.inside[1], ask.inside[2] };
    for (unsigned int i = first; list[i]; ++i)
    {
        float* const at = list[i] + 18;
        float* const speed = list[i] + 24;
        // Born behind a wall, as they are thrown about their source: on this side of it instead.
        if (born)
            for (int half = 0; half < 4 && world::smoke::parted(cells, above, Vec3{ at[0], at[1], at[2] }); ++half)
                for (int axis = 0; axis < 3; ++axis) at[axis] = half < 3 ? 0.5f * (at[axis] + (&above.x)[axis]) : (&above.x)[axis];
        const Vec3 here = { at[0], at[1], at[2] };
        const float time = born ? dt : dt + 0.011f;     // one step may be left from the picture before
        const Vec3 next = { at[0] + speed[0] * time, at[1] + speed[1] * time, at[2] + speed[2] * time };
        if (world::smoke::parted(cells, here, next))
        {
            // Along the wall it goes on.
            for (int axis = 0; axis < 3; ++axis)
            {
                Vec3 one = here;
                (&one.x)[axis] += speed[axis] * time;
                if (world::smoke::parted(cells, here, one)) speed[axis] *= -0.15f;
            }
            const Vec3 again = { at[0] + speed[0] * time, at[1] + speed[1] * time, at[2] + speed[2] * time };
            if (world::smoke::parted(cells, here, again)) speed[0] = speed[1] = speed[2] = 0.0f;
        }
        // As large as it is now, without the curves. Its scale takes away what is too much.
        unsigned char* const particle = reinterpret_cast<unsigned char*>(list[i]);
        unsigned short& scale = *reinterpret_cast<unsigned short*>(particle + 0x92);
        const float size = psmPlainSize(lines, descriptor, particle), wanted = size * whole;
        if (!(wanted > 0.1f))
            continue;
        float low[3], high[3], most = wanted;
        world::smoke::clearAbout(cells, here, 2.0f * wanted, low, high);
        for (int axis = 0; axis < 3; ++axis) most = (std::min)(most, 0.65f * (low[axis] + high[axis]));
        for (int axis = 0; axis < 3; ++axis)
        {
            const float middle = 0.5f * (high[axis] - low[axis]), room = (std::min)(0.8f * most, 0.5f * (low[axis] + high[axis]));
            // Never what it stands on: the depth buffer cuts it off there.
            const float away = high[axis] < room ? (std::max)(high[axis] - room, middle) : low[axis] < room && axis != 1 ? (std::min)(room - low[axis], middle) : 0.0f;
            at[axis] += (std::min)((std::max)(away, -push), push);
        }
        const float is = scale ? scale * (1.0f / 4096.0f) : 1.0f, to = (std::max)(most / size, 0.05f);
        const float now = to < is ? (born ? to : (std::max)(to, is - 10.0f * whole * dt)) : (std::min)(to, is + 1.5f * whole * dt);
        scale = now == 1.0f ? 0 : static_cast<unsigned short>((std::min)((std::max)(now * 4096.0f, 1.0f), 65535.0f));
    }
}

// ---- what pulls at them, once in each update before they are moved. Places in [18], speeds in [24].
static void psmPull(const EffectLines& lines, void* self, float dt)
{
    if (lines.turbulence <= 0.0f && lines.vortex == 0.0f && lines.hugGround <= 0.0f)
        return;
    float** const list = psmInstanceA<float**>(self, 0x24);
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    const float now = static_cast<float>(psmSightNow() % 1000000u) * 0.001f;
    const float scale = psmScaleOf(self), eddy = lines.eddy * scale, turns = scale == 1.0f ? lines.vortex : lines.vortex / std::sqrt(scale);
    world::IHeightmapCluster* const land = lines.hugGround > 0.0f
        ? reinterpret_cast<world::IHeightmapCluster*>(reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_heightmapCluster) : 0;
    for (unsigned int i = 0; list[i]; ++i)
    {
        float* const at = list[i] + 18;
        float* const speed = list[i] + 24;
        if (lines.turbulence > 0.0f)
        {
            // Three waves that run across each other: near ones are pulled alike, and nothing gathers in one place.
            const float x = at[0] / eddy, y = at[1] / eddy, z = at[2] / eddy, pull = lines.turbulence * dt * 0.7f;
            speed[0] += pull * (std::sin(1.9f * y + 1.1f * now) + std::cos(2.3f * z - 0.7f * now));
            speed[1] += pull * (std::sin(2.1f * z + 0.9f * now) + std::cos(1.7f * x - 1.3f * now));
            speed[2] += pull * (std::sin(2.2f * x + 0.8f * now) + std::cos(1.8f * y - 1.0f * now));
        }
        if (lines.vortex != 0.0f)
        {
            const float x = at[0] - source.x, z = at[2] - source.z, away = std::sqrt(x * x + z * z), wide = (std::max)(lines.vortexRadius * scale, 0.05f);
            const float angle = 6.2831853f * turns * dt * (away > wide ? wide * wide / (away * away) : 1.0f), c = std::cos(angle), s = std::sin(angle);
            at[0] = source.x + x * c + z * s;
            at[2] = source.z + z * c - x * s;
            const float ahead = speed[0], aside = speed[2];
            speed[0] = ahead * c + aside * s;
            speed[2] = aside * c - ahead * s;
        }
        if (land)
        {
            const float before = static_cast<float>(land->getHeightInWorldCoords(at[0] - speed[0] * dt, at[2] - speed[2] * dt));
            const float here = static_cast<float>(land->getHeightInWorldCoords(at[0], at[2]));
            at[1] += (here - before) * lines.hugGround;                 // up and down with the slope
            if (speed[1] > 0.0f) speed[1] *= (std::max)(0.0f, 1.0f - 4.0f * lines.hugGround * dt);
            speed[1] -= (std::max)(0.0f, at[1] - here - 0.5f) * 2.0f * lines.hugGround * dt;
        }
    }
}

static bool psmBear(void* self, float time);                                                            // ParticleLinesBirth.inl
static void psmPieces(const EffectLines& lines, void* self, unsigned int before, float elapsed);        // ParticlePieces.inl

// The one picture of a beam: it stands where its source is now, and its speed, which moves nothing here, is the way to its end.
static void psmBeam(const EffectLines& lines, void* self)
{
    const bool plays = psmInstanceA<unsigned char>(self, 0x14C) != 0 && psmHolds(lines, self);      // +0x128 is whether it is seen
    if (plays && !psmInstanceA<unsigned int>(self, 0x28))
        psmBear(self, psmInstanceA<float>(self, 0xE8));
    float** const list = psmInstanceA<float**>(self, 0x24);
    if (!list[0])
        return;
    Vec3 way = { 0.0f, 0.0f, 0.0f };
    if (plays) psmRay(self, lines.beam, way);
    const float* const from = &psmInstanceA<Vec3>(self, 0xB4).x;
    const float* const along = &way.x;
    const bool local = psmDescriptor0<unsigned char>(psmInstanceA<void*>(self, 0x2C), 0x21D) != 0;     // it moves with its source: then its place is within that
    float* const bounds = &psmInstanceA<float>(self, 0xFC);
    for (unsigned int i = 0; list[i]; ++i)
    {
        float* const particle = list[i];
        if (!plays) particle[27] = particle[28];                    // gone with the next update
        for (int k = 0; k < 3; ++k)
        {
            particle[18 + k] = local ? 0.0f : from[k];
            particle[6 + k] = from[k];
            particle[24 + k] = along[k];
            bounds[k] = (std::min)(bounds[k], (std::min)(from[k], from[k] + along[k]));
            bounds[3 + k] = (std::max)(bounds[3 + k], (std::max)(from[k], from[k] + along[k]));
        }
    }
}

// Six vertices of that picture, across the way to the eye. `output`: as psmWriteParticleVertices has written them.
static void psmBeamCorners(const EffectLines& lines, const unsigned char* particle, unsigned char* output)
{
    const float* const from = reinterpret_cast<const float*>(particle + 0x18);
    const float* const way = reinterpret_cast<const float*>(particle + 0x60);
    const Vec3& eye = g_psmSight.eye;
    const float to[3] = { eye.x - from[0], eye.y - from[1], eye.z - from[2] };
    float side[3] = { way[1] * to[2] - way[2] * to[1], way[2] * to[0] - way[0] * to[2], way[0] * to[1] - way[1] * to[0] };
    const float length = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    static const unsigned char kFar[6] = { 1, 1, 0, 0, 1, 0 };
    static const signed char kRight[6] = { -1, 1, -1, -1, 1, 1 };
    float half[2];                                                   // at its source and at its end: never thinner than about a pixel
    for (int end = 0; end < 2; ++end)
    {
        const float x = to[0] - way[0] * end, y = to[1] - way[1] * end, z = to[2] - way[2] * end;
        half[end] = length > 0.0001f ? (std::max)(0.5f * lines.beamWidth, 0.0006f * std::sqrt(x * x + y * y + z * z)) / length : 0.0f;
    }
    for (int i = 0; i < 6; ++i)
    {
        float* const vertex = reinterpret_cast<float*>(output + i * 64);
        for (int k = 0; k < 3; ++k) vertex[k] = from[k] + way[k] * kFar[i] + side[k] * half[kFar[i]] * kRight[i];
        vertex[5] = 0.0f;
    }
}

// fx.stretch where the processor makes the pictures: along the way that it flies over the screen, and longer by what it flies in that time, as openbf2_cardparticles.fx has it.
static void psmStreakCorners(const EffectLines& lines, const unsigned char* particle, unsigned char* output)
{
    void* const descriptor = psmLookupParticleTemplate(*reinterpret_cast<const unsigned short*>(particle + 4));
    if (psmDescriptor0<unsigned char>(descriptor, 0x21D))
        return;                                                      // it moves with its source: its speed is one within that
    const float* const at = reinterpret_cast<const float*>(particle + 0x18);
    const float* const way = reinterpret_cast<const float*>(particle + 0x60);
    const Vec3& eye = g_psmSight.eye;
    const float to[3] = { eye.x - at[0], eye.y - at[1], eye.z - at[2] };
    const float side[3] = { way[1] * to[2] - way[2] * to[1], way[2] * to[0] - way[0] * to[2], way[0] * to[1] - way[1] * to[0] };
    const float along[3] = { to[1] * side[2] - to[2] * side[1], to[2] * side[0] - to[0] * side[2], to[0] * side[1] - to[1] * side[0] };
    const float away = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]), across = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    if (!(away > 0.01f) || !(across > 0.05f * away))
        return;                                                      // it stands, or flies at the eye
    const float* const look = &psmDescriptor0<float>(descriptor, 0x13C);
    const float t = at[3], own = (std::min)(((look[24] * t + look[25]) * t + look[26]) * t + look[27], 1.0f) * look[3];
    const float wide = (std::max)(own + reinterpret_cast<const float*>(output)[5], 0.0f), half = wide + 0.5f * lines.stretch * across / away;
    static const signed char kRight[6] = { -1, 1, -1, -1, 1, 1 }, kAhead[6] = { 1, 1, -1, -1, 1, -1 };
    for (int i = 0; i < 6; ++i)
    {
        float* const vertex = reinterpret_cast<float*>(output + i * 64);
        for (int k = 0; k < 3; ++k) vertex[k] = at[k] + side[k] / across * (wide * kRight[i]) + along[k] / (across * away) * (half * kAhead[i]);
        vertex[5] = -own;                                            // the shader adds nothing to that
        reinterpret_cast<short*>(vertex)[24] = 0;                    // and does not turn the texture
        reinterpret_cast<short*>(vertex)[25] = 0x7FFF;
    }
}

static void psmIfBeam(const unsigned char* particle, unsigned char* output)
{
    const EffectLines* const lines = g_psmAnyLines ? psmLinesById(*reinterpret_cast<const unsigned short*>(particle + 4)) : 0;
    if (!lines) return;
    if (lines->beam > 0.0f) psmBeamCorners(*lines, particle, output);
    else if (lines->stretch > 0.0f) psmStreakCorners(*lines, particle, output);
}

static void psmShape(const EffectLines& lines, void* descriptor, float* place, float* direction);       // ParticleLinesBirth.inl
static void psmPlaceAboutEye(const EffectLines& lines, float* particle);
static void psmPlaceOnGround(const EffectLines& lines, float* particle);
static void psmBursts(const EffectLines& lines, void* self);
static double psmWayFrequency(const EffectLines& lines, void* self);
static bool psmForCard(const EffectLines& lines, void* descriptor);                                     // ParticleCard.inl
static void psmToCard(const EffectLines& lines, void* self, unsigned int first);
static void psmPrepareLines();                                                                          // ParticleLook.inl

// [CHOSEN, not recovered] docs/effects.md. What the fx. lines of a mod do to sprites (RendMisc/EffectLines.h), for every renderer: how many are born and where, what pulls at them, how
// they look over their life and what follows them. Included inside the manager's anonymous namespace, before the instances; ParticleLinesBirth.inl after them.

static IParticleSystemTemplate* psmLookupParticleTemplate(unsigned short id);        // ParticleRendererGpu.inl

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

// True when the mod says something else than before.
static bool psmLinesBegin(float dt)
{
    bool changed = false;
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

static void psmLinesEnd()                               // the game makes them when this update is over
{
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

static float g_psmGround[0x800][3];                      // under the source that made something last, of each template with fx.groundColor
static bool  g_psmGroundKnown[0x800];

static void psmTakeGround(const EffectLines& lines, void* self)
{
    if (lines.groundColour <= 0.0f)
        return;
    const unsigned int id = psmDescriptor0<unsigned short>(psmInstanceA<void*>(self, 0x2C), 4) & 0x7FFu;
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    if (groundcolour::at(source.x, source.z, g_psmGround[id])) g_psmGroundKnown[id] = true;
}

static void psmGroundOn(const EffectLines& lines, unsigned int id, float* colour)
{
    if (lines.groundColour <= 0.0f || !g_psmGroundKnown[id & 0x7FFu])
        return;
    const float bright = 2.0f * (0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2]);
    for (int k = 0; k < 3; ++k) colour[k] += (g_psmGround[id & 0x7FFu][k] * bright - colour[k]) * lines.groundColour;
}

static void psmLook(float* parameters, void* descriptor)
{
    const EffectLines* const lines = psmLinesOf(descriptor);
    if (!lines)
        return;
    if (lines->sizePoints > 0)                          // the size comes with each picture: psmLookOf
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

// What its curves add to the size of a picture and leave of what it covers. `most`: particleMaxSize.
static bool psmLookOf(unsigned int id, float t, float& larger, float& covers)
{
    const EffectLines* const lines = g_psmAnyLines ? psmLinesById(id) : 0;
    if (!lines || (lines->sizePoints == 0 && lines->opacityPoints == 0))
        return false;
    larger = lines->sizePoints > 0 ? effectCurve(lines->sizeCurve, lines->sizePoints, t) * static_cast<IParticleSpriteSystemTemplate*>(psmLookupParticleTemplate(static_cast<unsigned short>(id)))->getParticleMaxSize() : 0.0f;
    covers = lines->opacityPoints > 0 ? effectCurve(lines->opacityCurve, lines->opacityPoints, t) : 1.0f;
    return true;
}

// ---- what pulls at them, once in each update before they are moved. Places in [18], speeds in [24].
static void psmPull(const EffectLines& lines, void* self, float dt)
{
    if (lines.turbulence <= 0.0f && lines.vortex == 0.0f && lines.hugGround <= 0.0f)
        return;
    float** const list = psmInstanceA<float**>(self, 0x24);
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    const float now = static_cast<float>(psmSightNow() % 1000000u) * 0.001f;
    world::IHeightmapCluster* const land = lines.hugGround > 0.0f
        ? reinterpret_cast<world::IHeightmapCluster*>(reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_heightmapCluster) : 0;
    for (unsigned int i = 0; list[i]; ++i)
    {
        float* const at = list[i] + 18;
        float* const speed = list[i] + 24;
        if (lines.turbulence > 0.0f)
        {
            // Three waves that run across each other: near ones are pulled alike, and nothing gathers in one place.
            const float x = at[0] / lines.eddy, y = at[1] / lines.eddy, z = at[2] / lines.eddy, pull = lines.turbulence * dt * 0.7f;
            speed[0] += pull * (std::sin(1.9f * y + 1.1f * now) + std::cos(2.3f * z - 0.7f * now));
            speed[1] += pull * (std::sin(2.1f * z + 0.9f * now) + std::cos(1.7f * x - 1.3f * now));
            speed[2] += pull * (std::sin(2.2f * x + 0.8f * now) + std::cos(1.8f * y - 1.0f * now));
        }
        if (lines.vortex != 0.0f)
        {
            const float x = at[0] - source.x, z = at[2] - source.z, away = std::sqrt(x * x + z * z), wide = (std::max)(lines.vortexRadius, 0.05f);
            const float angle = 6.2831853f * lines.vortex * dt * (away > wide ? wide * wide / (away * away) : 1.0f), c = std::cos(angle), s = std::sin(angle);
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

static void psmShape(const EffectLines& lines, void* descriptor, float* place, float* direction);       // ParticleLinesBirth.inl
static void psmPlaceAboutEye(const EffectLines& lines, float* particle);
static void psmBursts(const EffectLines& lines, void* self);
static double psmWayFrequency(const EffectLines& lines, void* self);
static bool psmForCard(const EffectLines& lines, void* descriptor);                                     // ParticleCard.inl
static void psmToCard(const EffectLines& lines, void* self, unsigned int first);
static void psmPrepareLines();                                                                          // ParticleLook.inl

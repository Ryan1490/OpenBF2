// [CHOSEN, not recovered] docs/effects.md, "On the graphics card". Sprites of an effect that only decorates (fx.decor), and that need no order among each other (fx.solid, or
// additive), go to the graphics card as soon as they are born (CardParticles.h). Without Direct3D 12 they stay here, as many as the files of 2005 ask for.

static bool psmForCard(const EffectLines& lines, void* descriptor)
{
    return lines.decor && (lines.solid || psmDescriptor0<int>(descriptor, 0x78) == 2) && !psmDescriptor0<unsigned char>(descriptor, 0x21D) && cardparticles::ready();
}

static float psmOver(const float* curve, float t)
{
    return (std::min)((std::max)(((curve[0] * t + curve[1]) * t + curve[2]) * t + curve[3], 0.0f), 1.0f);
}

static cardparticles::Kind psmCardKind(const EffectLines& lines, void* descriptor)
{
    cardparticles::Kind kind = cardparticles::Kind();
    kind.pull = psmDescriptor0<float>(descriptor, 0x8C);
    kind.air = psmDescriptor0<float>(descriptor, 0x90);
    ::memcpy(kind.pullOver, &psmDescriptor0<float>(descriptor, 0x10C), sizeof(kind.pullOver));
    ::memcpy(kind.airOver, &psmDescriptor0<float>(descriptor, 0x11C), sizeof(kind.airOver));
    kind.wind = reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_windEnabled ? psmDescriptor0<float>(descriptor, 0xA4) : 0.0f;
    kind.turbulence = lines.turbulence;
    kind.eddy = lines.eddy;
    kind.vortex = lines.vortex;
    kind.vortexRadius = lines.vortexRadius;
    kind.bounces = psmDescriptor0<unsigned char>(descriptor, 0xEC) != 0;
    kind.normal = psmDescriptor0<float>(descriptor, 0xF0);
    kind.along = psmDescriptor0<float>(descriptor, 0xF4);
    kind.rest = kind.bounces ? lines.rest : 0.0f;
    kind.walled = kind.bounces || lines.walls > 0.0f;
    if (!kind.bounces) { kind.normal = 0.3f; kind.along = 0.6f; }               // sparks, off a ceiling
    kind.life = psmLongestLife(reinterpret_cast<IParticleSystemTemplate*>(descriptor));
    kind.moreSize = std::fabs(psmDescriptor0<float>(descriptor, 0x1B4));
    kind.moreLight = std::fabs(psmDescriptor0<float>(descriptor, 0x1B8));
    kind.moreSpin = std::fabs(psmDescriptor0<float>(descriptor, 0x94));
    kind.times = lines.count;
    for (int i = 0; i < lines.chains; ++i) kind.kept = kind.kept || lines.chain[i].when != EffectLines::Birth;
    kind.solid = lines.solid;
    kind.lit = lines.lit;
    kind.stretch = lines.stretch;

    const float* const look = &psmDescriptor0<float>(descriptor, 0x13C);        // psmLook says what is where
    for (int i = 0; i < cardparticles::kSteps; ++i)
    {
        const float t = static_cast<float>(i) / (cardparticles::kSteps - 1);
        kind.sizes[i] = look[3] * (lines.sizePoints > 0 ? effectCurve(lines.sizeCurve, lines.sizePoints, t) : psmOver(look + 24, t));
        kind.covers[i] = lines.opacityPoints > 0 ? effectCurve(lines.opacityCurve, lines.opacityPoints, t) : psmOver(look + 20, t);
        if (lines.hot[0] > 0.0f)
            psmHotColour(lines.hot[0] + (lines.hot[1] - lines.hot[0]) * t, kind.colours[i]);
        else
        {
            for (int k = 0; k < 3; ++k) kind.colours[i][k] = look[8 + k] + (look[12 + k] - look[8 + k]) * psmOver(look + 16, t);
            psmGroundOn(lines, psmDescriptor0<unsigned short>(descriptor, 4), kind.colours[i]);
        }
    }
    kind.pivot[0] = psmDescriptor0<float>(descriptor, 0x1AC);
    kind.pivot[1] = psmDescriptor0<float>(descriptor, 0x1B0);
    void* const region = psmDescriptor0<void*>(descriptor, 0x260);
    kind.texture = region ? static_cast<dx9rend::TextureAtlasEntry*>(region)->page : static_cast<dx9rend::EngineTexture*>(psmDescriptor0<void*>(descriptor, 0x25C));
    kind.picture[0] = psmDescriptor0<short>(descriptor, 0x21E) * 0.000030518509f;
    kind.picture[1] = psmDescriptor0<short>(descriptor, 0x220) * 0.000030518509f;
    kind.picture[2] = look[0];
    kind.picture[3] = look[1];
    kind.columns = static_cast<int>((std::max)(psmDescriptor0<unsigned int>(descriptor, 0xE4), 1u));
    kind.pictures = static_cast<int>((std::max)(psmDescriptor0<unsigned int>(descriptor, 0xE0), 1u));
    kind.speed = psmDescriptor0<unsigned char>(descriptor, 0xD4) ? psmDescriptor0<float>(descriptor, 0xD0) : 0.0f;
    return kind;
}

// Those that were born in this update: the ones from `first` on. The card has them from here, but for those that something follows (EffectLines::Chain).
static void psmToCard(const EffectLines& lines, void* self, unsigned int first)
{
    unsigned int& all = psmInstanceA<unsigned int>(self, 0x28);
    if (all <= first)
        return;
    const unsigned int count = all - first;
    ParticleSystemManager* const manager = reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager);
    void* const descriptor = psmInstanceA<void*>(self, 0x2C);
    const unsigned int id = psmDescriptor0<unsigned short>(descriptor, 4) & 0x7FFu;
    if (!cardparticles::knows(id) || lines.groundColour > 0.0f)
        cardparticles::begin(id, psmCardKind(lines, descriptor));
    const Vec3& source = psmInstanceA<Vec3>(self, 0xB4);
    world::IHeightmapCluster* const land = reinterpret_cast<world::IHeightmapCluster*>(manager->m_heightmapCluster);
    const float ground = land ? static_cast<float>(land->getHeightInWorldCoords(source.x, source.z)) : -1.0e6f;
    const float larger = (std::max)(psmScaleOf(self), 0.016f);
    static std::vector<cardparticles::Made> made;
    made.resize(count);
    float** const list = psmInstanceA<float**>(self, 0x24) + first;
    bool kept = false;
    for (int i = 0; i < lines.chains; ++i) kept = kept || lines.chain[i].when != EffectLines::Birth;
    for (unsigned int i = 0; i < count; ++i)
    {
        float* const particle = list[i];
        cardparticles::Made& one = made[i];
        for (int k = 0; k < 3; ++k)
        {
            one.place[k] = particle[18 + k];
            one.speed[k] = particle[24 + k];
        }
        one.age = particle[27];
        one.life = particle[28];
        one.angle = particle[32];
        one.spin = particle[31];
        one.larger = particle[10];
        one.brighter = particle[4];
        one.ground = ground;
        one.rested = 0.0f;
        one.picture = particle[30];
        one.chance = std::floor(larger * 64.0f + 0.5f);
        if (kept)
            continue;
        psmRecordLink(particle, 0) = manager->m_type0FreeList;
        --manager->m_type0LiveCount;
        manager->m_type0FreeList = particle;
    }
    if (!kept)
    {
        list[0] = 0;
        all = first;
    }
    const Vec3 wind = manager->m_windEnabled && manager->m_windManager
        ? reinterpret_cast<world::WindManager*>(manager->m_windManager)->getWind(source) : Vec3{ 0.0f, 0.0f, 0.0f };
    const float x = source.x - g_psmSight.eye.x, y = source.y - g_psmSight.eye.y, z = source.z - g_psmSight.eye.z, metres = std::sqrt(x * x + y * y + z * z);
    cardparticles::take(id, source, wind, &made[0], static_cast<unsigned int>(made.size()), metres > 60.0f ? 60.0f / metres : 1.0f);
}

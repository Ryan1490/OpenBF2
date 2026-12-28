// [CHOSEN, not recovered] docs/effects.md. fx.shape, fx.burst and fx.perMetre: ParticleLines.inl.

// Where one is born and where it flies to, before it is turned by randomDirectionAngle, in the space of the source.
static void psmShape(const EffectLines& lines, void* descriptor, float* place, float* direction)
{
    if (lines.shape == EffectLines::NoShape || lines.shape == EffectLines::Camera)
        return;
    const Vec3 asked = reinterpret_cast<IParticleSystemTemplate*>(descriptor)->getEmitDirection();
    float axis[3] = { asked.x, asked.y, asked.z };
    const float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (length > 0.001f) { axis[0] /= length; axis[1] /= length; axis[2] /= length; }
    else { axis[0] = axis[2] = 0.0f; axis[1] = 1.0f; }
    const bool steep = std::fabs(axis[1]) > 0.9f;
    float side[3] = { steep ? 1.0f : axis[2], 0.0f, steep ? 0.0f : -axis[0] };             // across it
    const float along = side[0] * axis[0] + side[2] * axis[2];
    for (int i = 0; i < 3; ++i) side[i] -= along * axis[i];
    const float wide = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    for (int i = 0; i < 3; ++i) side[i] /= wide;
    const float other[3] = { axis[1] * side[2] - axis[2] * side[1], axis[2] * side[0] - axis[0] * side[2], axis[0] * side[1] - axis[1] * side[0] };
    if (lines.shape == EffectLines::Row)
    {
        const float t = (psmChance() - 0.5f) * lines.size;
        for (int i = 0; i < 3; ++i) { place[i] = side[i] * t; direction[i] = axis[i]; }
        return;
    }
    const float turn = 6.2831853f * psmChance(), c = std::cos(turn), s = std::sin(turn), share = std::sqrt(psmChance());
    float out[3];
    for (int i = 0; i < 3; ++i) out[i] = side[i] * c + other[i] * s;
    if (lines.shape == EffectLines::Cone)
    {
        // Those that are born farther out also fly farther out: a spray, and not a cloud.
        const float radius = lines.width * share, lean = lines.size * 0.017453293f * (lines.width > 0.0f ? 0.65f * share + 0.35f * psmChance() : share);
        for (int i = 0; i < 3; ++i) { place[i] = out[i] * radius; direction[i] = axis[i] * std::cos(lean) + out[i] * std::sin(lean); }
    }
    else if (lines.shape == EffectLines::Ring)
    {
        const float radius = (std::max)(0.0f, lines.size + (psmChance() - 0.5f) * lines.width);
        for (int i = 0; i < 3; ++i) { place[i] = out[i] * radius; direction[i] = out[i]; }
    }
    else
        for (int i = 0; i < 3; ++i) { place[i] = out[i] * lines.size * share; direction[i] = axis[i]; }
}

static void psmPlaceAboutEye(const EffectLines& lines, float* particle)
{
    if (lines.shape != EffectLines::Camera)
        return;
    const Vec3& eye = g_psmSight.eye;
    const float high = lines.width > 0.0f ? lines.width : lines.size;
    particle[18] = eye.x + (psmChance() - 0.5f) * lines.size;
    particle[19] = eye.y + (psmChance() - 0.5f) * high;
    particle[20] = eye.z + (psmChance() - 0.5f) * lines.size;
}

static void psmPlaceOnGround(const EffectLines& lines, float* particle)
{
    if (lines.fromRay > 0.0f)
        for (int k = 0; k < 3; ++k) particle[18 + k] = (&g_psmRayEnd.x)[k];
    if (lines.fromGround <= 0.0f)
        return;
    bool water = false;
    particle[19] = psmFloor(Vec3{ particle[18], 0.0f, particle[20] }, water) + 0.1f;
    particle[25] = (std::max)(particle[25], 0.0f);          // a barrel that points down does not send it into the ground
}

// One that was born at `time`, of the clock of its source (+0xE8), and has lived since.
static bool psmBear(void* self, float time)
{
    if (psmInstanceA<unsigned int>(self, 0x28) >= psmInstanceA<unsigned int>(self, 0x220))
        return false;
    const float now = psmInstanceA<float>(self, 0xE8), last = psmInstanceA<float>(self, 0xEC);
    const float share = now > last ? (std::min)((std::max)((time - last) / (now - last), 0.0f), 1.0f) : 0.0f;
    const Vec3& from = psmInstanceA<Vec3>(self, 0xC0);
    const Vec3& to = psmInstanceA<Vec3>(self, 0xB4);
    const Vec3 at = { from.x + (to.x - from.x) * share, from.y + (to.y - from.y) * share, from.z + (to.z - from.z) * share };
    psmInstanceA<Vec3>(self, 0xA4) = at;
    float* const particle = psmCounted(psmType0NewParticle(self));
    if (!particle)
        return false;
    particle[24] += psmInstanceA<float>(self, 0x18);
    particle[25] += psmInstanceA<float>(self, 0x1C);
    particle[26] += psmInstanceA<float>(self, 0x20);
    psmType0AdvanceParticle(self, particle, psmInstanceA<unsigned int>(self, 0x28) - 1, (std::max)(now - time, 0.0f), 1);
    return true;
}

static void psmBursts(const EffectLines& lines, void* self)
{
    if (!lines.bursts || !psmInstanceA<unsigned char>(self, 0x128))
        return;
    const float last = psmInstanceA<float>(self, 0xEC), now = psmInstanceA<float>(self, 0xE8);
    for (int i = 0; i < lines.bursts; ++i)
        if (lines.burst[i].at >= last && lines.burst[i].at < now)
            for (int k = 0, many = static_cast<int>(lines.burst[i].many * g_psmDriven.times[EffectLines::Count] + 0.5f); k < many && psmBear(self, lines.burst[i].at); ++k) {}
}

// How many a second fx.perMetre makes of the way in this update. Smaller ones are so much nearer to each other.
static double psmWayFrequency(const EffectLines& lines, void* self)
{
    const Vec3& from = psmInstanceA<Vec3>(self, 0xC0);
    const Vec3& to = psmInstanceA<Vec3>(self, 0xB4);
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z, step = g_psmSight.step;
    return step > 0.0f ? lines.perMetre * std::sqrt(x * x + y * y + z * z) / (step * psmScaleOf(self)) : 0.0;
}

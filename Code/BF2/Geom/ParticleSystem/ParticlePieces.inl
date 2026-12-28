// [CHOSEN, not recovered] docs/effects.md. What the pieces of a MeshParticleSystem do on their way: fx.trail and fx.on birth. Included inside the manager's anonymous namespace.
//
// All the pieces of a source leave their smoke in one instance of the sprites that fx.trail names, and not in one each, as ParticleSystemEmitter has it: fifty of them cost what one does.

static std::unordered_map<const void*, IParticleSystemInstance*> g_psmTails;        // by the instance of the pieces; 0: there is no such system
static std::vector<IParticleSystemInstance*> g_psmTailsDone;                        // the pieces are gone; their smoke fades by itself

static IParticleSystemInstance* psmTailOf(const EffectLines& lines, void* self)
{
    const std::unordered_map<const void*, IParticleSystemInstance*>::const_iterator known = g_psmTails.find(self);
    if (known != g_psmTails.end())
        return known->second;
    IParticleSystemTemplate* const made = psmFindTemplateByName(lines.trail);
    IParticleSystemInstance* tail = 0;
    if (made && g_psmTypes[psmDescriptor0<unsigned short>(made, 4) & 0x7FFu] == 0)
        tail = reinterpret_cast<IParticleSystemManager*>(g_ParticleSystemManager)->createInstance(made);
    else
        ::renddx9abi::logf("Effects: fx.trail %s: there is no SpriteParticleSystem of that name", lines.trail);
    if (tail)
    {
        const Vec3& at = psmInstanceB<Vec3>(self, 0xB4);
        psmInstanceA<Vec3>(tail, 0xA4) = psmInstanceA<Vec3>(tail, 0xB4) = psmInstanceA<Vec3>(tail, 0xC0) = at;
        psmGiveScale(self, tail);
        tail->reserved03(false);                        // it plays; it stands still, so its own fx.perMetre makes nothing
    }
    g_psmTails[self] = tail;
    return tail;
}

// `before`: how many pieces there were before those of this update were born.
static void psmPieces(const EffectLines& lines, void* self, unsigned int before, float elapsed)
{
    float** const list = psmInstanceB<float**>(self, 0x14);
    const unsigned int count = psmInstanceB<unsigned int>(self, 0x28);
    static const float up[3] = { 0.0f, 1.0f, 0.0f };
    for (unsigned int i = before; lines.chains && i < count; ++i)
        psmFollow(psmInstanceB<void*>(self, 0x2C), EffectLines::Birth, &psmRuntimeField<float>(list[i], 0x50), up);
    if (!lines.trail || !count || !(elapsed > 0.0f))
        return;
    IParticleSystemInstance* const tail = psmTailOf(lines, self);
    if (!tail)
        return;
    const EffectLines* const its = psmLinesOf(psmInstanceA<void*>(tail, 0x2C));
    const float often = (its && its->perMetre > 0.0f ? its->perMetre : 2.0f) / psmScaleOf(self);
    Vec3& at = psmInstanceA<Vec3>(tail, 0xA4);
    psmDrive(its, tail);                                // what is made now goes by its own lines, and not by those of the source before it
    if (its) psmTakeGround(*its, tail);
    for (unsigned int i = 0; i < count; ++i)
    {
        const Vec3& place = psmRuntimeField<Vec3>(list[i], 0x50);
        const Vec3& speed = psmRuntimeField<Vec3>(list[i], 0x84);
        const float way = std::sqrt(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z) * elapsed;
        for (int left = static_cast<int>((std::min)(often * way + psmChance(), 64.0f)); left > 0; --left)
        {
            if (psmInstanceA<unsigned int>(tail, 0x28) >= psmInstanceA<unsigned int>(tail, 0x220))
                break;
            const float ago = psmChance() * elapsed;
            at = Vec3{ place.x - speed.x * ago, place.y - speed.y * ago, place.z - speed.z * ago };
            if (float* const particle = psmCounted(psmType0NewParticle(tail)))
                psmType0AdvanceParticle(tail, particle, static_cast<int>(psmInstanceA<unsigned int>(tail, 0x28)) - 1, ago, 1u);
        }
    }
    at = psmInstanceA<Vec3>(tail, 0xB4);
}

// This instance is about to be deleted: of pieces, or of their smoke.
static void psmDropTail(const void* instance)
{
    if (g_psmTails.empty() && g_psmTailsDone.empty())
        return;
    g_psmTailsDone.erase(std::remove(g_psmTailsDone.begin(), g_psmTailsDone.end(), static_cast<const IParticleSystemInstance*>(instance)), g_psmTailsDone.end());
    const std::unordered_map<const void*, IParticleSystemInstance*>::iterator of = g_psmTails.find(instance);
    if (of != g_psmTails.end())
    {
        if (of->second) g_psmTailsDone.push_back(of->second);       // not now: the manager is on its way through those that it deletes
        g_psmTails.erase(of);
    }
    for (std::unordered_map<const void*, IParticleSystemInstance*>::iterator i = g_psmTails.begin(); i != g_psmTails.end(); ++i)
        if (i->second == instance) i->second = 0;
}

static void psmTailsEnd()
{
    std::vector<IParticleSystemInstance*> done;
    done.swap(g_psmTailsDone);
    for (IParticleSystemInstance* const tail : done)
        reinterpret_cast<IParticleSystemManager*>(g_ParticleSystemManager)->removeInstance(tail);     // it stops, and is gone once nothing of it is in the air
}

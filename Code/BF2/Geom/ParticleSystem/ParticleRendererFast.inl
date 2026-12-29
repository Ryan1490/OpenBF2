// [CHOSEN, not recovered] openbf2.effects.fast: the sorted and the additive sprites with less work of the processor. The picture is the same. Included inside the manager's anonymous namespace.
//
// - The sort moves keys and not the particles, which lie all over the pool.
// - The six vertices of a picture are written with SSE2.
// - Fewer draws. The original game cuts the draw wherever the texture changes on the way from far to near, so two clouds at the same distance cost a draw for nearly every picture. The order only counts
//   where pictures lie over each other on the screen. A picture may go into an earlier draw with its texture if it touches nothing in the draws between. Whether it does is looked up in a grid of
//   32 x 16 squares over the screen, always on the safe side.
// - The order of additive pictures never counts, so their groups are put together by texture.
// Taken from BF2CE (5005a14bc and 8243af7a7, GPL-3.0), with the mist and the snow of our weather added.

struct PsmSortKey { unsigned int key; unsigned int index; };

// Ascending and stable, as psmSortParticles. `keyOffset`: a float that is never below zero, or its bits.
static void psmSortFast(unsigned char** table, unsigned int count, unsigned int keyOffset)
{
    static std::vector<PsmSortKey> keys, other;         // used again: no memory for each frame
    static std::vector<unsigned char*> pointers;
    if (count < 2)
        return;
    if (keys.size() < count) { keys.resize(count); other.resize(count); pointers.resize(count); }
    static unsigned int places[3][2048];
    ::memset(places, 0, sizeof(places));
    for (unsigned int i = 0; i < count; ++i)
    {
        const unsigned int key = psmDrawField<unsigned int>(table[i], keyOffset);
        keys[i].key = key;
        keys[i].index = i;
        pointers[i] = table[i];
        ++places[0][key & 2047u];
        ++places[1][(key >> 11) & 2047u];
        ++places[2][key >> 22];
    }
    PsmSortKey* from = keys.data();
    PsmSortKey* to = other.data();
    for (unsigned int pass = 0; pass < 3; ++pass)
    {
        const unsigned int shift = 11u * pass;
        if (places[pass][(from[0].key >> shift) & 2047u] == count)
            continue;                                   // all keys are equal here
        unsigned int sum = 0;
        for (unsigned int i = 0; i < 2048; ++i) { const unsigned int n = places[pass][i]; places[pass][i] = sum; sum += n; }
        for (unsigned int i = 0; i < count; ++i)
            to[places[pass][(from[i].key >> shift) & 2047u]++] = from[i];
        PsmSortKey* const swap = from; from = to; to = swap;
    }
    for (unsigned int i = 0; i < count; ++i)
        table[i] = pointers[from[i].index];
}

#if defined(PSM_SSE2)
// The bytes of psmWriteParticleVertices, with what the mist leaves of a picture and what snow does to it (docs/weather.md).
static void psmWriteParticleVerticesFast(unsigned char* renderer, unsigned char* particle, unsigned char* output, bool additive)
{
    const float size = psmDrawField<float>(particle, 0xC);
    float minimumSize = psmDrawField<float>(particle, 8);
    if (size < minimumSize) minimumSize = size;
    const float index = static_cast<float>(static_cast<signed char>(psmSpriteField<unsigned char*>(renderer, 0x1DC0)[psmDrawField<unsigned short>(particle, 4)]));
    const Vec3& place = *reinterpret_cast<const Vec3*>(particle + 0x18);
    const float clear = (additive ? weatherfx::throughMist(place) : weatherfx::smokeThroughMist(place)) * dx9rend::smokevolumes::through(place);
    __m128 packed = _mm_castsi128_ps(_mm_cvtsi32_si128(psmDrawField<int>(particle, 0x10)));
    if (!additive)
    {
        const weatherfx::SnowPuff& puff = psmPuffs[static_cast<int>(index)];
        if (puff.strength > 0.0f)
        {
            minimumSize = weatherfx::lowerEndOf(puff, size, minimumSize);
            packed = _mm_mul_ss(packed, _mm_set_ss(puff.left));
        }
    }
    const __m128 first = _mm_loadu_ps(&psmDrawField<float>(particle, 0x18));
    float larger = 0.0f, covers = 1.0f;
    psmLookOf(particle, psmDrawField<float>(particle, 0x24), larger, covers);
    const __m128 second = _mm_mul_ps(_mm_add_ps(_mm_move_ss(_mm_loadu_ps(&psmDrawField<float>(particle, 0x24)), _mm_set_ss(index)), _mm_set_ps(0.0f, 0.0f, larger, 0.0f)),
                                     _mm_set_ps(1.0f, clear * covers, 1.0f, 1.0f));
    const float left = -1.0f - psmDrawField<float>(particle, 0x34), right = 1.0f - psmDrawField<float>(particle, 0x34);
    const float top = 1.0f - psmDrawField<float>(particle, 0x38), bottom = -1.0f - psmDrawField<float>(particle, 0x38);
    const __m128 above = _mm_movelh_ps(_mm_setzero_ps(), _mm_unpacklo_ps(_mm_set_ss(size), packed));
    const __m128 below = _mm_movelh_ps(_mm_setzero_ps(), _mm_unpacklo_ps(_mm_set_ss(minimumSize), packed));
    const __m128 third[4] = {
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(left), _mm_set_ss(top)), above, _MM_SHUFFLE(3, 2, 1, 0)),
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(right), _mm_set_ss(top)), above, _MM_SHUFFLE(3, 2, 1, 0)),
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(left), _mm_set_ss(bottom)), below, _MM_SHUFFLE(3, 2, 1, 0)),
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(right), _mm_set_ss(bottom)), below, _MM_SHUFFLE(3, 2, 1, 0)) };
    const __m128i turn = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(particle + 0x3C));
    const int frames = psmDrawField<int>(particle, 0x44);
    const __m128i fourth[4] = {
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, 0x7FFF8000, frames)),
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, 0x7FFF7FFF, frames)),
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, static_cast<int>(0x80008000u), frames)),
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, static_cast<int>(0x80007FFFu), frames)) };
    static const unsigned char corners[6] = { 0, 1, 2, 2, 1, 3 };
    for (unsigned int i = 0; i < 6; ++i)
    {
        float* const vertex = reinterpret_cast<float*>(output + i * 64);
        _mm_storeu_ps(vertex, first);
        _mm_storeu_ps(vertex + 4, second);
        _mm_storeu_ps(vertex + 8, third[corners[i]]);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(vertex + 12), fourth[corners[i]]);
    }
    psmIfBeam(particle, output);
}

static void psmParticleSoon(const void* particle) { _mm_prefetch(static_cast<const char*>(particle), _MM_HINT_T0); _mm_prefetch(static_cast<const char*>(particle) + 64, _MM_HINT_T0); }
#else
static void psmWriteParticleVerticesFast(unsigned char* renderer, unsigned char* particle, unsigned char* output, bool additive) { psmWriteParticleVertices(renderer, particle, output, additive); }
static void psmParticleSoon(const void*) {}
#endif

enum { PsmGridAcross = 32, PsmGridDown = 16, PsmLookBack = 24 };

struct PsmGridBox { int left, right, top, bottom; };    // squares, the last one included. right < left: not on the screen

// The squares a picture can touch. The size is worked out as in vsParticle (Particles.fx), from the seven Vec4 of the template.
static PsmGridBox psmParticleBox(unsigned char* renderer, unsigned char* particle, const float* parameters)
{
    const PsmGridBox everywhere = { 0, PsmGridAcross - 1, 0, PsmGridDown - 1 };
    const float* const at = &psmDrawField<float>(particle, 0x18);
    const float* const view = psmSpriteField<Mat4>(renderer, 0x1C58).m;
    const float* const projection = psmSpriteField<Mat4>(renderer, 0x1CD8).m;
    const float x = at[0] * view[0] + at[1] * view[4] + at[2] * view[8] + view[12];
    const float y = at[0] * view[1] + at[1] * view[5] + at[2] * view[9] + view[13];
    const float z = at[0] * view[2] + at[1] * view[6] + at[2] * view[10] + view[14];
    const float w = z * projection[11] + projection[15];
    const EffectLines* const lines = g_psmAnyLines ? psmLinesById(psmDrawField<unsigned short>(particle, 4)) : 0;
    if (!(w > 0.01f) || (lines && lines->beam > 0.0f))
        return everywhere;
    const float t = psmDrawField<float>(particle, 0x24);
    const float* const graph = parameters + 24;
    float part = ((graph[0] * t + graph[1]) * t + graph[2]) * t + graph[3];
    if (!(part < 1.0f)) part = 1.0f;
    float larger = 0.0f, covers = 1.0f;
    psmLookOf(particle, t, larger, covers);
    float size = std::fabs(part * parameters[3] + psmDrawField<float>(particle, 0x28) + larger) * 1.001f;
    if (lines && lines->stretch > 0.0f)
    {
        const float* const way = &psmDrawField<float>(particle, 0x60);
        size += 0.5f * lines->stretch * std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    }
    const float halfX = size * (1.0f + std::fabs(psmDrawField<float>(particle, 0x34)));
    const float halfY = size * (1.0f + std::fabs(psmDrawField<float>(particle, 0x38)));
    const float scaleX = 0.5f * PsmGridAcross / w, scaleY = 0.5f * PsmGridDown / w;
    const float middleX = (x * projection[0] + z * projection[8] + projection[12]) * scaleX + 0.5f * PsmGridAcross;
    const float middleY = (y * projection[5] + z * projection[9] + projection[13]) * scaleY + 0.5f * PsmGridDown;
    const float sideX = halfX * std::fabs(projection[0]) * scaleX + 0.01f, sideY = halfY * std::fabs(projection[5]) * scaleY + 0.01f;
    const float left = middleX - sideX, right = middleX + sideX, bottom = middleY - sideY, top = middleY + sideY;
    if (!(right - left < 1.0e6f) || !(top - bottom < 1.0e6f))
        return everywhere;                              // not a number, or far too large
    if (right < 0.0f || left >= PsmGridAcross || top < 0.0f || bottom >= PsmGridDown)
    {
        const PsmGridBox nowhere = { 0, -1, 0, -1 };
        return nowhere;
    }
    const PsmGridBox box = { left > 0.0f ? static_cast<int>(left) : 0, right < PsmGridAcross ? static_cast<int>(right) : PsmGridAcross - 1,
                             bottom > 0.0f ? static_cast<int>(bottom) : 0, top < PsmGridDown ? static_cast<int>(top) : PsmGridDown - 1 };
    return box;
}

struct PsmTextureGroup
{
    void* texture;                                      // or `own`
    const PsmOwnLook* own;                              // drawn by openbf2_particles.fx; 0: by the shader of the game
    int first, last;                                    // places in the segment, linked by psmNext
    unsigned int count;
    unsigned int squares[PsmGridDown];
};

// Sorts the particles begin..end (in the order from far to near) into draws. `next` links the particles of one draw.
static void psmGroupByTexture(unsigned char* renderer, unsigned char** farthest, unsigned int count, std::vector<PsmTextureGroup>& groups, std::vector<int>& next)
{
    const unsigned char* const mapping = psmSpriteField<unsigned char*>(renderer, 0x1DC0);
    const unsigned char* const parameters = psmSpriteField<unsigned char*>(renderer, 0x1DC8);
    groups.clear();
    next.assign(count, -1);
    for (unsigned int i = 0; i < count; ++i)
    {
        if (i + 4 < count) psmParticleSoon(farthest[-static_cast<int>(i) - 4]);
        unsigned char* const particle = *(farthest - i);
        const unsigned int id = psmDrawField<unsigned short>(particle, 4) & 0x7FFu;
        const PsmOwnLook* const own = g_psmOwn[id] || !g_psmShineCount ? g_psmOwn[id] : psmLamplitOf(id, &psmDrawField<float>(particle, 0x18));
        void* const texture = own ? const_cast<PsmOwnLook*>(own) : psmRecordPointer<void*>(particle, 0);
        const PsmGridBox box = psmParticleBox(renderer, particle,
            reinterpret_cast<const float*>(parameters + 112u * mapping[psmDrawField<unsigned short>(particle, 4)]));
        const unsigned int row = box.right < box.left ? 0u : (0xFFFFFFFFu >> (31 - (box.right - box.left))) << box.left;
        PsmTextureGroup* place = 0;
        for (std::size_t back = 0; back < groups.size() && back < PsmLookBack; ++back)
        {
            PsmTextureGroup& group = groups[groups.size() - 1 - back];
            if (group.texture == texture) { place = &group; break; }
            unsigned int touched = 0;
            for (int y = box.top; y <= box.bottom; ++y) touched |= group.squares[y] & row;
            if (touched) break;
        }
        if (!place)
        {
            groups.push_back(PsmTextureGroup());
            place = &groups.back();
            place->texture = texture;
            place->own = own;
            place->first = static_cast<int>(i);
        }
        else
            next[place->last] = static_cast<int>(i);
        place->last = static_cast<int>(i);
        ++place->count;
        for (int y = box.top; y <= box.bottom; ++y) place->squares[y] |= row;
    }
}

static void psmDrawHaze(unsigned char* renderer, std::vector<unsigned char*>& hazed);        // ParticleHaze.inl

// All sorted sprites of the prepared view. Only while the blend mode cannot change between them (m_forceSortedParticleType off).
static bool psmDrawSortedParticlesFast(unsigned char* renderer)
{
    static std::vector<PsmTextureGroup> groups;         // used again: no memory for each frame
    static std::vector<int> next;
    static std::vector<unsigned char*> hazed;           // those of fx.haze: last, and in no order
    hazed.clear();
    unsigned int& remaining = psmSpriteField<unsigned int>(renderer, 0x1C38);
    const int startIndex = psmSpriteField<int>(renderer, 4);
    unsigned char** const farthest = psmSpriteField<unsigned char**>(renderer, 0x18) + startIndex;
    const unsigned int count = remaining;
    psmLampsOfPass();
    psmParticleBlend(psmDrawField<unsigned short>(*farthest, 0x90) != 0);
    void* const effect = psmSpriteField<void*>(renderer, 0x1DD0);
    void* const buffer = psmSpriteField<void*>(renderer, 0x1DCC);
    void* texture = 0;
    bool begun = false, viewed = false;
    enum { Nothing, Theirs, Ours } open = Nothing;      // whose effect has begun
    for (unsigned int done = 0; done < count;)
    {
        const unsigned int end = psmBatchSortedParticles(renderer, done, count);
        psmGroupByTexture(renderer, farthest - done, end - done, groups, next);
        unsigned char* output = psmLockParticleVertices(renderer, (end - done) * 6, !begun);
        begun = true;
        bool templates = false;                         // ours has the ten templates of this batch
        if (!output) { psmParticleDrawDebug(668, "Failed to lock"); return false; }
        for (const PsmTextureGroup& group : groups)
            for (int i = group.first; i >= 0; i = next[i], output += 6 * 64)
            {
                if (group.own && group.own->haze > 0.0f)
                {
                    hazed.push_back(farthest[-static_cast<int>(done) - i]);
                    output -= 6 * 64;
                    continue;
                }
                if (next[i] >= 0) psmParticleSoon(farthest[-static_cast<int>(done) - next[i]]);
                psmWriteParticleVerticesFast(renderer, farthest[-static_cast<int>(done) - i], output, false);
            }
        dx9rend::vertexBufferUnlock(buffer);
        for (const PsmTextureGroup& group : groups)
        {
            if (group.own && group.own->haze > 0.0f)
                continue;
            const bool ours = group.own && psmOwnReady();
            void* const colour = group.own ? static_cast<void*>(group.own->colour) : group.texture;
            if (open != (ours ? Ours : Theirs))
            {
                if (open != Nothing) dx9rend::effectEnd(open == Ours ? static_cast<void*>(g_psmOwnEffect) : effect);
                if (open == Ours) dx9rend::stateManagerPop();
                if (ours)
                {
                    if (!viewed)
                    {
                        bool soft = false;
                        for (const PsmOwnLook* one : g_psmOwn) soft = soft || (one && one->soft > 0.0f);
                        psmOwnView(soft);
                        viewed = true;
                    }
                    dx9rend::stateManagerPush();
                }
                else
                {
                    texture = colour;
                    psmSortedParticleTexture(renderer, texture);
                    psmParticleTechnique(renderer, false);
                    dx9rend::effectBegin(effect);
                    dx9rend::effectBeginPass(effect, 0);
                }
            }
            if (ours)
            {
                if (!templates)
                    psmOwnRaw()->SetVectorArray("PictureTemplate", reinterpret_cast<const D3DXVECTOR4*>(psmSpriteField<unsigned char*>(renderer, 0x1DC8)), 70);
                if (open != Ours || group.own != texture)
                {
                    if (open == Ours) dx9rend::effectEnd(g_psmOwnEffect);
                    psmOwnLook(*group.own);
                    dx9rend::effectSetTechniqueByName(g_psmOwnEffect, std::string(group.own->relief[0] && group.own->relief[1] ? "PictureRelief" : "PicturePlain"));
                    dx9rend::effectBegin(g_psmOwnEffect);
                    dx9rend::effectBeginPass(g_psmOwnEffect, 0);
                    texture = const_cast<PsmOwnLook*>(group.own);
                }
                else if (!templates)
                    psmOwnRaw()->CommitChanges();
                templates = true;
            }
            else if (colour != texture)
            {
                texture = colour;
                psmSortedParticleTexture(renderer, texture);
            }
            open = ours ? Ours : Theirs;
            psmCountParticleDraw(0);
            psmSubmitParticleVertices(renderer, group.count * 6);
        }
        done = end;
    }
    psmSpriteField<unsigned int>(renderer, 0x1C2C) += count;
    remaining = 0;
    psmSpriteField<int>(renderer, 4) = startIndex - static_cast<int>(count);
    if (open == Theirs) dx9rend::effectEnd(effect);
    if (open == Ours)
    {
        dx9rend::effectEnd(g_psmOwnEffect);
        dx9rend::stateManagerPop();
    }
    if (viewed) psmOwnDone();
    if (!hazed.empty()) psmDrawHaze(renderer, hazed);
    return true;
}

// Additive pictures add up, in any order: the groups with one texture come together, in the order in which the textures first appear.
static void psmGroupAdditive(PsmDrawGroup* groups, unsigned int count)
{
    for (unsigned int begin = 0; begin < count;)
    {
        void* const texture = psmParticleDescriptorTexture(psmInstanceA<unsigned char*>(groups[begin].instance, 0x2C));
        unsigned int place = begin + 1;
        for (unsigned int i = place; i < count; ++i)
            if (psmParticleDescriptorTexture(psmInstanceA<unsigned char*>(groups[i].instance, 0x2C)) == texture)
            {
                const PsmDrawGroup keep = groups[i];
                for (unsigned int j = i; j > place; --j) groups[j] = groups[j - 1];
                groups[place++] = keep;
            }
        begin = place;
    }
}

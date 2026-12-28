// [CHOSEN, not recovered] docs/effects.md. Sorted sprites with a look of their own: fx.reliefMap, fx.motionMap and fx.softEdge (openbf2_particles.fx). Direct3D 12; elsewhere they are
// drawn as those of 2005. They keep their place in the order from far to near: ParticleRendererFast.inl draws them between the others.

struct PsmOwnLook
{
    float soft, lit, motion, glow, haze;
    dx9rend::EngineTexture* colour;
    dx9rend::EngineTexture* relief[2];
    dx9rend::EngineTexture* moves;
    float sheet[4], columns, rows;                      // of the first picture on `colour`
};
static dx9rend::IRenderView* g_psmDrawnView = 0;        // the one that is drawn: what one holds has a view of its own, with another angle
static PsmOwnLook* g_psmOwn[0x800];                     // by the number of the template; 0: none
static dx9rend::Effect* g_psmOwnEffect = 0;
static bool g_psmOwnRefused = false;

static dx9rend::EngineTexture* psmOwnTexture(const char* name, const std::string& of)
{
    if (!name)
        return 0;
    if (!::renddx9abi::engineFileExists(std::string(name) + ".dds"))
    {
        ::renddx9abi::logf("Effects: %s wants %s.dds, which is not there; it is drawn without", of.c_str(), name);
        return 0;
    }
    return static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(std::string(name)));
}

static void psmForgetLooks()
{
    for (PsmOwnLook*& one : g_psmOwn)
    {
        if (!one) continue;
        for (dx9rend::EngineTexture* texture : { one->relief[0], one->relief[1], one->moves })
            if (texture) dx9rend::textureReleaseRef(texture);
        delete one;
        one = 0;
    }
}

static void psmMakeLook(unsigned int id, const EffectLines& lines, void* descriptor)
{
    std::unique_ptr<PsmOwnLook> look(new PsmOwnLook());
    look->soft = lines.decor ? lines.softEdge : (std::min)(lines.softEdge, 0.3f);
    look->lit = lines.lit;
    look->glow = lines.glow;
    look->haze = lines.haze;
    void* const region = psmDescriptor0<void*>(descriptor, 0x260);
    look->colour = region ? static_cast<dx9rend::TextureAtlasEntry*>(region)->page : static_cast<dx9rend::EngineTexture*>(psmDescriptor0<void*>(descriptor, 0x25C));
    look->relief[0] = psmOwnTexture(lines.relief[0], g_psmNames[id]);
    look->relief[1] = psmOwnTexture(lines.relief[1], g_psmNames[id]);
    look->moves = psmOwnTexture(lines.motionMap, g_psmNames[id]);
    look->motion = look->moves ? lines.motion : 0.0f;
    look->sheet[0] = psmDescriptor0<short>(descriptor, 0x21E) * 0.000030518509f;
    look->sheet[1] = psmDescriptor0<short>(descriptor, 0x220) * 0.000030518509f;
    look->sheet[2] = psmDescriptor0<float>(descriptor, 0x13C);
    look->sheet[3] = psmDescriptor0<float>(descriptor, 0x140);
    const unsigned int columns = (std::max)(psmDescriptor0<unsigned int>(descriptor, 0xE4), 1u), pictures = (std::max)(psmDescriptor0<unsigned int>(descriptor, 0xE0), 1u);
    look->columns = static_cast<float>(columns);
    look->rows = static_cast<float>((pictures + columns - 1) / columns);
    if (look->soft > 0.0f || look->motion > 0.0f || look->haze > 0.0f || (look->relief[0] && look->relief[1]))
        g_psmOwn[id] = look.release();
}

// When the lines of the mod are there, and again when they have changed: what an effect needs is ready before it plays for the first time.
static bool psmOwnReady();
static void psmPrepareHaze();                           // ParticleHaze.inl
static void psmPrepareLines()
{
    psmForgetLooks();
    const bool card = cardparticles::ready();
    bool looks = false, hazes = false, cards = false;
    for (std::map<unsigned short, IParticleSystemTemplate*>::const_iterator i = g_templatesById.begin(); i != g_templatesById.end(); ++i)
    {
        const EffectLines* const lines = i->second && g_psmTypes[i->first & 0x7FFu] == 0 ? psmLinesById(i->first) : 0;
        if (!lines)
            continue;
        if (lines->groundColour > 0.0f)
            groundcolour::prepare();
        if (!card)
            continue;
        if (lines->hasLook())
            psmMakeLook(i->first & 0x7FFu, *lines, i->second);
        if (psmForCard(*lines, i->second))
        {
            cardparticles::begin(i->first & 0x7FFu, psmCardKind(*lines, i->second));
            cards = true;
        }
        looks = looks || lines->hasLook();
        hazes = hazes || lines->haze > 0.0f;
    }
    // Their shaders, too. Compiled at the first draw, all three of them stop the picture just when the first shell strikes.
    if (cards) cardparticles::prepare();
    if (looks) psmOwnReady();
    if (hazes) psmPrepareHaze();
}

static void psmOwnGive(const char* name, const void* value)
{
    if (dx9rend::ShaderParameter* const parameter = dx9rend::effectGetShaderParameterBorrowedTyped(g_psmOwnEffect, std::string(name)))
        parameter->setValue(value, 0);
}
static void psmOwnGive4(const char* name, float x, float y, float z, float w)
{
    const float value[4] = { x, y, z, w };
    psmOwnGive(name, value);
}
static ID3DXEffect* psmOwnRaw() { return static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_psmOwnEffect)); }

static bool psmOwnReady()
{
    if (!g_psmOwnEffect && !g_psmOwnRefused && !dx9rend::engineshader::isThere("shaders/openbf2_particles"))
        return false;                                   // a mod with a manifest goes without: the loader would stop the game with a box
    if (!g_psmOwnEffect && !g_psmOwnRefused)
    {
        g_psmOwnEffect = static_cast<dx9rend::Effect*>(dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_particles"));
        g_psmOwnRefused = !g_psmOwnEffect || !dx9rend::effectD3dxHandle(g_psmOwnEffect);
        if (g_psmOwnRefused)
            ::renddx9abi::logf("Effects: shaders/openbf2_particles.fx is missing or was refused; smoke is drawn as in 2005");
    }
    return g_psmOwnEffect && !g_psmOwnRefused;
}

// The lamps, flashes and flames that light the smoke of this picture most: brighter, larger, nearer.
static void psmOwnLamps(const Vec3& eye)
{
    enum { Most = 8 };
    static std::vector<world::LightSource*> lights;
    lights.clear();
    g_LightManager->getVisibleLightsByMask(lights, 0u, 0u);
    float places[Most][4] = {}, colours[Most][4] = {}, counts[Most] = {};
    int found = 0;
    for (world::LightSource* const light : lights)
    {
        const world::LightSourceTemplate* const made = static_cast<const world::LightSourceTemplate*>(light->getTemplate());
        const float range = light->getAttenuationRange2();
        if (!made || made->getLightTypeEnum() == 0 || !light->getEnabled() || range < 0.5f)     // 0: the sun
            continue;
        const Vec3& colour = light->getColor();
        const Vec3& place = light->getAbsolutePosition();
        const float x = place.x - eye.x, y = place.y - eye.y, z = place.z - eye.z;
        const float count = (std::max)(colour.x, (std::max)(colour.y, colour.z)) * range / (range + std::sqrt(x * x + y * y + z * z));
        if (!(count > 0.02f) || (found == Most && count <= counts[found - 1]))
            continue;
        int at = found < Most ? found++ : found - 1;
        for (; at > 0 && counts[at - 1] < count; --at)
        {
            counts[at] = counts[at - 1];
            ::memcpy(places[at], places[at - 1], sizeof(places[at]));
            ::memcpy(colours[at], colours[at - 1], sizeof(colours[at]));
        }
        counts[at] = count;
        const float where[4] = { place.x, place.y, place.z, 1.0f / range }, shines[4] = { colour.x, colour.y, colour.z, 0.0f };
        ::memcpy(places[at], where, sizeof(where));
        ::memcpy(colours[at], shines, sizeof(shines));
    }
    psmOwnRaw()->SetVectorArray("PictureLamp", reinterpret_cast<const D3DXVECTOR4*>(places), Most);
    psmOwnRaw()->SetVectorArray("PictureLampLight", reinterpret_cast<const D3DXVECTOR4*>(colours), Most);
}

// The view, once for all the sprites of a pass. `soft`: one of them has a soft edge.
static void psmOwnView(bool soft)
{
    dx9rend::IRenderView* const view = g_psmDrawnView ? g_psmDrawnView : dx9rend::rendererGetRenderView();
    const Mat4& camera = *view->getViewMatrixPtr();
    psmOwnGive("PictureView", view->getViewProjectionMatrixPtr());
    psmOwnGive4("PictureEye", camera.m[12], camera.m[13], camera.m[14], 0.0f);
    psmOwnGive4("PictureRight", camera.m[0], camera.m[1], camera.m[2], 0.0f);
    psmOwnGive4("PictureUp", camera.m[4], camera.m[5], camera.m[6], 0.0f);
    psmOwnGive("fogRange", dx9rend::raShaderConstantsAt(0xA8));
    psmOwnGive("fogColor", dx9rend::raShaderConstantsAt(0xBC));
    const Vec3& sun = g_LightManager->getEffectSunColor();
    const Vec3& shade = g_LightManager->getEffectShadowColor();
    const Vec3 way = g_LightManager->getSunDirection();
    psmOwnGive4("PictureSun", sun.x, sun.y, sun.z, 0.0f);
    psmOwnGive4("PictureShade", shade.x, shade.y, shade.z, 0.0f);
    psmOwnGive4("PictureSunWay", way.x, way.y, way.z, 0.0f);
    HemiMap* const map = g_HemiMapManager->getBaseHemiMap();
    const HemiMapInfo none = { 0.0f, 0.0f, 1.0f, 0.0f };
    const HemiMapInfo& info = map ? g_HemiMapManager->getHemiMapInfo(map) : none;
    psmOwnGive4("PictureHemi", info.positionX, info.positionZ, info.range, map ? map->falloff : 0.0f);
    psmOwnRaw()->SetTexture("PictureShadeMap", map && map->texture ? map->texture->baseTexture : 0);
    psmOwnLamps(Vec3{ camera.m[12], camera.m[13], camera.m[14] });
    dx9rend::scenedepth::Frame frame;
    const bool seen = soft && dx9rend::scenedepth::readNow(frame);
    psmOwnGive4("PictureScreen", seen ? frame.zero : 2.0f, seen ? frame.metres : -1.0e6f, seen ? 1.0f / frame.picture.Width : 0.0f, seen ? 1.0f / frame.picture.Height : 0.0f);
    psmOwnRaw()->SetTexture("PictureScene", seen ? frame.depth : 0);
}

static void psmOwnLook(const PsmOwnLook& look)
{
    ID3DXEffect* const raw = psmOwnRaw();
    const bool relief = look.relief[0] && look.relief[1];
    raw->SetTexture("PictureColour", look.colour ? look.colour->baseTexture : 0);
    raw->SetTexture("PictureReliefA", relief ? look.relief[0]->baseTexture : 0);
    raw->SetTexture("PictureReliefB", relief ? look.relief[1]->baseTexture : 0);
    raw->SetTexture("PictureMotion", look.moves ? look.moves->baseTexture : 0);
    psmOwnGive("PictureSheet", look.sheet);
    psmOwnGive4("PictureLook", look.haze > 0.0f ? (std::max)(look.soft, 0.4f) : look.soft, look.lit, look.motion, look.haze > 0.0f ? look.haze : relief ? look.glow : 0.0f);
    psmOwnGive4("PictureGrid", look.columns, look.rows, 0.0f, 0.0f);
}

static void psmReleaseHaze();                           // ParticleHaze.inl

static void psmReleaseLooks()
{
    psmForgetLooks();
    psmReleaseHaze();
    if (g_psmOwnEffect)
        dx9rend::effectRelease(g_psmOwnEffect);
    g_psmOwnEffect = 0;
    g_psmOwnRefused = false;
    g_psmLinesVersion = 0xFFFFFFFFu;                    // and all is made anew
}

// What the effect holds of the level goes with it.
static void psmOwnDone()
{
    if (!g_psmOwnEffect || !dx9rend::effectD3dxHandle(g_psmOwnEffect))
        return;
    static const char* const kTextures[] = { "PictureColour", "PictureReliefA", "PictureReliefB", "PictureMotion", "PictureShadeMap", "PictureScene" };
    for (const char* name : kTextures) psmOwnRaw()->SetTexture(name, 0);
}

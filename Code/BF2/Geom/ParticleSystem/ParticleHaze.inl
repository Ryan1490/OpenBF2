// [CHOSEN, not recovered] docs/effects.md, fx.haze. Hot air and the front of a blast: sprites that nobody sees and that bend what is behind them. Direct3D 12. They are drawn once all the
// other sprites of the world are there, first into a picture of their own that says how far each point is moved, then the picture so far is drawn over itself by that.

struct PsmHazePictures
{
    dx9rend::scenedepth::Picture bends;                 // half as wide and high: red across, green down, in shares of the picture
    dx9rend::scenedepth::Picture scene;                 // the picture so far, one sample per pixel
    D3DSURFACE_DESC made;
    bool failed;
};
static PsmHazePictures g_psmHaze = PsmHazePictures();
static dx9rend::scenedepth::Screen g_psmHazeScreen("shaders/openbf2_haze");

static void psmPrepareHaze() { g_psmHazeScreen.ready(); }

static void psmReleaseHaze()
{
    dx9rend::scenedepth::drop(g_psmHaze.bends);
    dx9rend::scenedepth::drop(g_psmHaze.scene);
    g_psmHazeScreen.release();
    g_psmHaze.made = D3DSURFACE_DESC();
    g_psmHaze.failed = false;
}

static bool psmHazeReady(const D3DSURFACE_DESC& target)
{
    PsmHazePictures& haze = g_psmHaze;
    if (haze.made.Width == target.Width && haze.made.Height == target.Height && haze.made.Format == target.Format)
        return !haze.failed;
    psmReleaseHaze();
    haze.made = target;
    haze.failed = !g_psmHazeScreen.ready()
        || !dx9rend::scenedepth::make(haze.bends, (target.Width + 1) / 2, (target.Height + 1) / 2, D3DUSAGE_RENDERTARGET, D3DFMT_G16R16F)
        || !dx9rend::scenedepth::make(haze.scene, target.Width, target.Height, D3DUSAGE_RENDERTARGET, target.Format);
    if (haze.failed)
        ::renddx9abi::logf("Effects: no room for the pictures of fx.haze, or shaders/openbf2_haze.fx is missing; hot air is not drawn");
    return !haze.failed;
}

// `hazed`: those of this pass. Their order does not count.
static void psmDrawHaze(unsigned char* renderer, std::vector<unsigned char*>& hazed)
{
    dx9rend::scenedepth::Frame frame;
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    if (!psmOwnReady() || !dx9rend::scenedepth::readNow(frame) || !psmHazeReady(frame.picture) || FAILED(device->StretchRect(frame.target, 0, g_psmHaze.scene.surface, 0, D3DTEXF_NONE)))
        return;
    std::sort(hazed.begin(), hazed.end(), [](const unsigned char* a, const unsigned char* b) { return psmDrawField<unsigned short>(const_cast<unsigned char*>(a), 4) < psmDrawField<unsigned short>(const_cast<unsigned char*>(b), 4); });
    psmOwnView(true);                                       // before the target changes: the depth is only read for the picture of the scene
    dx9rend::scenedepth::Bracket scene(frame);
    scene.select(g_psmHaze.bends.surface);
    device->Clear(0, 0, D3DCLEAR_TARGET, 0, 1.0f, 0);
    ID3DXEffect* const raw = psmOwnRaw();
    dx9rend::effectSetTechniqueByName(g_psmOwnEffect, std::string("PictureHaze"));
    for (std::size_t from = 0; from < hazed.size();)
    {
        const unsigned short id = psmDrawField<unsigned short>(hazed[from], 4);
        std::size_t to = from;
        while (to < hazed.size() && psmDrawField<unsigned short>(hazed[to], 4) == id) ++to;
        const PsmOwnLook* const own = g_psmOwn[id & 0x7FFu];
        const unsigned int count = static_cast<unsigned int>(to - from);
        unsigned char* output = own ? psmLockParticleVertices(renderer, count * 6, false) : 0;
        if (output)
        {
            for (std::size_t i = from; i < to; ++i, output += 6 * 64)
            {
                psmWriteParticleVerticesFast(renderer, hazed[i], output, true);
                for (int corner = 0; corner < 6; ++corner) psmDrawField<float>(output + corner * 64, 0x10) = 0.0f;      // the first of the templates below
            }
            dx9rend::vertexBufferUnlock(psmSpriteField<void*>(renderer, 0x1DCC));
            float parameters[28];
            void* const descriptor = psmLookupParticleTemplate(id);
            ::memcpy(parameters, &psmDescriptor0<float>(descriptor, 0x13C), sizeof(parameters));
            psmLook(parameters, descriptor);
            raw->SetVectorArray("PictureTemplate", reinterpret_cast<const D3DXVECTOR4*>(parameters), 7);
            psmOwnLook(*own);
            dx9rend::effectBegin(g_psmOwnEffect);
            dx9rend::effectBeginPass(g_psmOwnEffect, 0);
            psmCountParticleDraw(0);
            psmSubmitParticleVertices(renderer, count * 6);
            dx9rend::effectEnd(g_psmOwnEffect);
        }
        from = to;
    }
    psmOwnDone();
    const float width = static_cast<float>(frame.picture.Width), height = static_cast<float>(frame.picture.Height);
    g_psmHazeScreen.give4("HazeDepth", frame.zero, frame.metres, 1.0f / width, 1.0f / height);
    ID3DXEffect* const apply = g_psmHazeScreen.raw();
    apply->SetTexture("SceneDepth", frame.depth);
    apply->SetTexture("ScenePicture", g_psmHaze.scene.texture);
    apply->SetTexture("HazeBends", g_psmHaze.bends.texture);
    scene.select(frame.target);
    g_psmHazeScreen.pass("HazeApply");
    apply->SetTexture("SceneDepth", 0);                     // the effect keeps no reference
    apply->SetTexture("ScenePicture", 0);
    apply->SetTexture("HazeBends", 0);
}

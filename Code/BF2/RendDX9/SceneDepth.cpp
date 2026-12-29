// [CHOSEN, not recovered] See SceneDepth.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SceneDepth.h"
#include "ContactShadows.h"
#include "SmokeVolumes.h"
#include "SunRays.h"
#include "TracerLights.h"
#include "../Geom/Lamps/Lamps.h"

#include "RendDX9Base.h"
#include "ShaderParameter.h"

#include "EngineShaderCompiler.h"

#include "../Core/DepthMode.h"
#include "../RendMisc/IRenderView.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_shaderManager;
void  vertexDeclarationBind(void* wrapper);
void* effectD3dxHandle(void* effect);
void  rendererDrawPrimitiveUP(unsigned int primCount, const void* data, unsigned int stride, unsigned int type);

namespace scenedepth {
namespace {

struct State
{
    Picture      depth;
    unsigned int width, height;             // of the depth buffer it was made for
    bool         failed;                    // for that size; not tried again
    void*        quad;                      // the vertex declaration of the passes
};
State g_state;

IDirect3DDevice9* device() { return static_cast<IDirect3DDevice9*>(renderDevice()); }

template <class T> void dropObject(T*& what)
{
    if (what)
        what->Release();
    what = 0;
}

bool ready(const D3DSURFACE_DESC& depth)
{
    if (g_state.width == depth.Width && g_state.height == depth.Height)
        return !g_state.failed;
    releaseDeviceObjects();
    g_state.width  = depth.Width;
    g_state.height = depth.Height;
    g_state.failed = !make(g_state.depth, depth.Width, depth.Height, D3DUSAGE_DEPTHSTENCIL, static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')));
    if (g_state.failed)
        ::renddx9abi::logf("SceneDepth: no readable depth buffer here; contact shadows and sun rays are not drawn");
    return !g_state.failed;
}

// False for the screen of a camera, a map, and wherever the depth cannot be read.
void seenBy(IRenderView& view, Frame& frame)
{
    const float* const projection = view.getProjectionMatrixPtr()->m;
    frame.camera = view.getViewMatrixPtr()->m;
    frame.across = 1.0f / projection[0];
    frame.up     = 1.0f / projection[5];
    frame.zero   = bf2depth::reversed() ? 1.0f - projection[10] : projection[10];       // openbf2_scenedepth.fxh, ProjectedDepth
    frame.metres = bf2depth::reversed() ? -projection[14] : projection[14];
}

bool read(Frame& frame)
{
    flushRenderTargetsSeam();
    IDirect3DSurface9* const own = rendererDepthStencilSurface();
    frame.target = stateManagerGetRenderTarget(0);
    D3DSURFACE_DESC depth;
    if (!frame.target || !own || FAILED(frame.target->GetDesc(&frame.picture)) || FAILED(own->GetDesc(&depth))
        || frame.picture.Width != depth.Width || frame.picture.Height != depth.Height)
        return false;
    IRenderView* const view = rendererGetRenderView();
    const float* const viewport = view->getViewport();
    const float* const projection = view->getProjectionMatrixPtr()->m;
    if (static_cast<unsigned int>(viewport[2]) != depth.Width || static_cast<unsigned int>(viewport[3]) != depth.Height
        || !(projection[0] > 0.0f) || !(projection[5] > 0.0f) || !(projection[11] > 0.5f) || !ready(depth))
        return false;
    if (FAILED(device()->StretchRect(own, 0, g_state.depth.surface, 0, D3DTEXF_NONE)))
    {
        g_state.failed = true;
        ::renddx9abi::logf("SceneDepth: this renderer cannot read the depth buffer, Direct3D 11 and 12 can (+dx11 1, +dx12 1); contact shadows and sun rays are not drawn");
        return false;
    }
    frame.depth  = g_state.depth.texture;
    seenBy(*view, frame);
    return true;
}

} // anonymous namespace

bool readNow(Frame& frame) { return read(frame); }

bool viewNow(Frame& frame)
{
    frame.target = stateManagerGetRenderTarget(0);
    frame.depth = 0;
    IRenderView* const view = rendererGetRenderView();
    const float* const projection = view->getProjectionMatrixPtr()->m;
    if (!frame.target || FAILED(frame.target->GetDesc(&frame.picture)) || !(projection[0] > 0.0f) || !(projection[5] > 0.0f) || !(projection[11] > 0.5f))
        return false;
    seenBy(*view, frame);
    return true;
}

bool make(Picture& picture, unsigned int width, unsigned int height, DWORD usage, D3DFORMAT format)
{
    return SUCCEEDED(device()->CreateTexture(width, height, 1, usage, format, D3DPOOL_DEFAULT, &picture.texture, 0))
        && SUCCEEDED(picture.texture->GetSurfaceLevel(0, &picture.surface));
}

void drop(Picture& picture)
{
    dropObject(picture.surface);
    dropObject(picture.texture);
}

bool Screen::ready()
{
    if (!m_effect && !engineshader::isThere(m_file))
        return false;
    if (!m_effect)
    {
        m_effect = static_cast<Effect*>(shaderManagerGetEffect(g_shaderManager, m_file));
        if (m_effect && !effectD3dxHandle(m_effect))
            ::renddx9abi::logf("SceneDepth: %s is missing or was refused; not drawn", m_file);
    }
    if (!g_state.quad)
    {
        const D3DVERTEXELEMENT9 corner[] = {
            { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() };
        g_state.quad = vertexDeclarationCreate(corner);
    }
    return m_effect && effectD3dxHandle(m_effect) && g_state.quad;
}

void Screen::release()
{
    if (m_effect)
        effectRelease(m_effect);
    m_effect = 0;
}

ID3DXEffect* Screen::raw() const { return static_cast<ID3DXEffect*>(effectD3dxHandle(m_effect)); }

void Screen::give(const char* semantic, const void* value) const
{
    if (ShaderParameter* const parameter = effectGetShaderParameterBorrowedTyped(m_effect, std::string(semantic)))
        parameter->setValue(value, 0);
}

void Screen::give4(const char* semantic, float x, float y, float z, float w) const
{
    const float value[4] = { x, y, z, w };
    give(semantic, value);
}

void Screen::pass(const char* technique) const
{
    static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
    effectSetTechniqueByName(m_effect, std::string(technique));
    vertexDeclarationBind(g_state.quad);
    effectBegin(m_effect);
    effectBeginPass(m_effect, 0);
    rendererDrawPrimitiveUP(2, kCorners, sizeof(kCorners[0]), D3DPT_TRIANGLESTRIP);
    effectEnd(m_effect);
}

void Screen::pass(const char* technique, const float (*corners)[3], unsigned int triangles) const
{
    effectSetTechniqueByName(m_effect, std::string(technique));
    vertexDeclarationBind(g_state.quad);
    effectBegin(m_effect);
    effectBeginPass(m_effect, 0);
    rendererDrawPrimitiveUP(triangles, corners, sizeof(corners[0]), D3DPT_TRIANGLELIST);
    effectEnd(m_effect);
}

void Screen::pass(const char* technique, void* declaration, const void* corners, unsigned int each, unsigned int triangles) const
{
    effectSetTechniqueByName(m_effect, std::string(technique));
    vertexDeclarationBind(declaration);
    effectBegin(m_effect);
    effectBeginPass(m_effect, 0);
    rendererDrawPrimitiveUP(triangles, corners, each, D3DPT_TRIANGLELIST);
    effectEnd(m_effect);
}

Bracket::Bracket(const Frame& frame) : m_target(frame.target)
{
    m_target->AddRef();
    device()->GetViewport(&m_viewport);
    stateManagerPush();
    stateManagerSetDepthStencilSurface(0);                  // it may have samples, and the pictures of the passes have none
}

Bracket::~Bracket()
{
    stateManagerPop();
    stateManagerSetRenderTarget(0, m_target);
    stateManagerSetDepthStencilSurface(rendererDepthStencilSurface());
    flushRenderTargetsSeam();
    device()->SetViewport(&m_viewport);                     // a new target sets it to its whole size
    m_target->Release();
}

void Bracket::select(IDirect3DSurface9* target)
{
    stateManagerSetRenderTarget(0, target);
    flushRenderTargetsSeam();
}

void drawPasses()
{
    const bool contact = contactshadows::settings().enabled, rays = sunrays::settings().enabled;
    Frame frame;
    if ((!contact && !rays) || cameraIsUnderWater() || !read(frame))
        return;
    if (contact)
        contactshadows::draw(frame);
    if (rays)
        sunrays::draw(frame);
}

void releaseDeviceObjects()
{
    drop(g_state.depth);
    if (g_state.quad)
        vertexDeclarationRelease(g_state.quad);
    g_state.quad = 0;
    g_state.width = g_state.height = 0;
    g_state.failed = false;
    contactshadows::releaseDeviceObjects();
    smokevolumes::releaseDeviceObjects();
    tracerlights::releaseDeviceObjects();
    geom::lamps::releaseDeviceObjects();
    sunrays::releaseDeviceObjects();
}

} // namespace scenedepth
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9

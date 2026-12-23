// [CHOSEN, not recovered] docs/graphics-settings.md. Direct3D 9 renderer for RmlUi, fixed function, no shaders.
// From BF2CE's ModernMenuRenderer (ce/feature/menu-rmlgui-rewrite 1a63121ec), without the parts for the credits, the
// background movie and pictures out of the game's archives.
#ifndef MENU_MODERN_RENDERER_H
#define MENU_MODERN_RENDERER_H

#include <RmlUi/Core/RenderInterface.h>

#include <d3d9.h>

#include <vector>

namespace modernmenu {

// All textures are D3DPOOL_MANAGED and geometry is kept in system memory, so a device reset needs
// no work here. The state block is created and released inside one frame for the same reason.
class RendererD3D9 : public Rml::RenderInterface
{
public:
    explicit RendererD3D9(IDirect3DDevice9* device);
    ~RendererD3D9() override;

    void setDevice(IDirect3DDevice9* device) { m_device = device; }

    // Saves the device state and sets the state the UI needs. Returns false if it cannot.
    // The UI is drawn into the rectangle; clearOutside paints the rest of the screen black.
    bool beginFrame(int x, int y, int width, int height, int screenWidth, int screenHeight, bool clearOutside);
    void endFrame();

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;
    void SetTransform(const Rml::Matrix4f* transform) override;

    // What is turned or scaled is cut off along its own edge, which no scissor can: with the stencil of the game's depth buffer, where that
    // has one. The picture of the game is done by then, and nobody reads it any more.
    void EnableClipMask(bool enable) override;
    void RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation) override;

private:
    struct Vertex
    {
        float    x, y, z;
        D3DCOLOR colour;
        float    u, v;
    };
    struct Geometry
    {
        std::vector<Vertex> vertices;
        std::vector<int>    indices;
    };

    IDirect3DDevice9*      m_device;
    int                    m_originX = 0;
    int                    m_originY = 0;
    IDirect3DStateBlock9*  m_saved;
    D3DMATRIX              m_transform;
    bool                   m_masks = false;     // there is a stencil
    DWORD                  m_mask = 0;          // its value inside
};

} // namespace modernmenu

#endif

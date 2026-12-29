// [CHOSEN, not recovered] What the passes over the finished world share: the depth of the scene in a texture, pictures of their own and the
// way back to the scene. docs/sun-rays.md, docs/contact-shadows.md.
#ifndef BF2_RENDDX9_SCENEDEPTH_H
#define BF2_RENDDX9_SCENEDEPTH_H

#include <d3d9.h>

#include <string>

struct ID3DXEffect;

namespace dice {
namespace hfe {
namespace dx9rend {

class Effect;

namespace scenedepth {

struct Picture
{
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;
};
bool make(Picture& picture, unsigned int width, unsigned int height, DWORD usage, D3DFORMAT format);
void drop(Picture& picture);

// The view the world was drawn with, and what it left behind.
struct Frame
{
    IDirect3DSurface9* target;
    D3DSURFACE_DESC    picture;             // of the target
    IDirect3DTexture9* depth;               // one sample per pixel, the nearest
    const float*       camera;              // rows: right, up, forward, the eye
    float              across, up;          // tangents of half the field of view
    float              zero, metres;        // depth in metres = metres / (value - zero)
};

// As the scene stands now. False for the screen of a camera, a map, and wherever the depth cannot be read.
bool readNow(Frame& frame);
// The same without the depth, which every renderer has.
bool viewNow(Frame& frame);

// An effect of the engine's own whose passes cover the picture.
class Screen
{
public:
    explicit Screen(const char* file) : m_file(file), m_effect(0) {}
    bool ready();                           // loads it
    void release();
    ID3DXEffect* raw() const;
    Effect* effect() const { return m_effect; }
    void give(const char* semantic, const void* value) const;
    void give4(const char* semantic, float x, float y, float z, float w) const;
    void pass(const char* technique) const;
    void pass(const char* technique, const float (*corners)[3], unsigned int triangles) const;     // a list of them, instead of the picture
    void pass(const char* technique, void* declaration, const void* corners, unsigned int each, unsigned int triangles) const;     // of vertices of its own

private:
    const char* const m_file;
    Effect*           m_effect;
};

// While it lives the passes draw where select() says and without the depth buffer; afterwards the scene goes on with the target, the depth
// buffer and the viewport it had.
class Bracket
{
public:
    explicit Bracket(const Frame& frame);
    ~Bracket();
    void select(IDirect3DSurface9* target);

private:
    Bracket(const Bracket&);
    Bracket& operator=(const Bracket&);

    IDirect3DSurface9* m_target;
    D3DVIEWPORT9       m_viewport;
};

// Between the solid world with the sky and everything one sees through: contact shadows, then sun rays, as far as they are on.
void drawPasses();

// Releases what a device reset requires, of the passes too.
void releaseDeviceObjects();

} // namespace scenedepth
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif

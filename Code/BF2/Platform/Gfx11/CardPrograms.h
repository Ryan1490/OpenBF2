// [CHOSEN, not recovered] DX12 renderer: programs that the card runs without drawing (rhi/Rhi.h, Compute), for the parts of the engine that leave their sums to it.
// Direct3D 9 and Direct3D 11 have none: whoever wants them asks cardPrograms() and does without.
#pragma once
#include <memory>
#include <string>

struct IDirect3DDevice9;
struct IDirect3DVertexBuffer9;
struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

class CardProgram {
public:
    virtual ~CardProgram() = default;
};

#if defined(BF2_GFX_DX11)

bool cardPrograms(IDirect3DDevice9* device);

// `text` is HLSL 5 whose entry point is "main". It reads constants (b0) and textures (t0 to t3, with s0, the nearest texel, and s1, a mean of four), and reads and
// writes buffers of makeStorage (u0 to u7). Null when it does not compile: `error` tells why. The compiled one stays in the shader cache.
std::unique_ptr<CardProgram> makeProgram(IDirect3DDevice9* device, const std::string& text, std::string& error);

// A buffer that programs write and a draw reads as vertices. Zeros at first; the processor cannot lock it.
IDirect3DVertexBuffer9* makeStorage(IDirect3DDevice9* device, unsigned bytes);

// Runs it before the next draw, `x` by `y` by `z` groups. What it reads and writes may be null, but for the first buffer.
bool runProgram(IDirect3DDevice9* device, const CardProgram& program, IDirect3DVertexBuffer9* const (&writes)[2], IDirect3DBaseTexture9* const (&reads)[4],
                const void* constants, unsigned bytes, unsigned x, unsigned y = 1, unsigned z = 1);

// The same with up to eight buffers.
bool runProgram(IDirect3DDevice9* device, const CardProgram& program, IDirect3DVertexBuffer9* const* writes, unsigned howMany, IDirect3DBaseTexture9* const (&reads)[4],
                const void* constants, unsigned bytes, unsigned x, unsigned y = 1, unsigned z = 1);

// Puts something into such a buffer, before the next program or draw.
bool writeStorage(IDirect3DDevice9* device, IDirect3DVertexBuffer9* storage, unsigned offset, const void* data, unsigned bytes);
// What programs have written becomes texels: `rowBytes` from row to row, a multiple of 256, and `offset` one of 512.
bool storageToTexture(IDirect3DDevice9* device, IDirect3DVertexBuffer9* storage, unsigned offset, unsigned rowBytes, IDirect3DBaseTexture9* texture, unsigned x, unsigned y, unsigned width, unsigned height);

// What every shader of every draw may read from now on, beside its own textures: buffers of makeStorage at t16 to t18, textures at t19 to t21. Null: zeros, black. The caller keeps them.
bool shareWithDraws(IDirect3DDevice9* device, IDirect3DVertexBuffer9* const (&buffers)[3], IDirect3DBaseTexture9* const (&textures)[3]);
// HLSL 5 that stands before the text of each shader of an effect that calls a function whose name begins with `name`. The effect itself only says what it looks like (a prototype), for what an effect of Direct3D 9 is made of
// has no words for such buffers. Before the first effect is compiled; empty takes it back.
void setSharedText(const std::string& name, const std::string& text);

#else // a renderer without that layer, as the one of the editor is: there are none

inline bool cardPrograms(IDirect3DDevice9*) { return false; }
inline std::unique_ptr<CardProgram> makeProgram(IDirect3DDevice9*, const std::string&, std::string&) { return std::unique_ptr<CardProgram>(); }
inline IDirect3DVertexBuffer9* makeStorage(IDirect3DDevice9*, unsigned) { return 0; }
inline bool runProgram(IDirect3DDevice9*, const CardProgram&, IDirect3DVertexBuffer9* const (&)[2], IDirect3DBaseTexture9* const (&)[4], const void*, unsigned, unsigned, unsigned = 1, unsigned = 1) { return false; }
inline bool runProgram(IDirect3DDevice9*, const CardProgram&, IDirect3DVertexBuffer9* const*, unsigned, IDirect3DBaseTexture9* const (&)[4], const void*, unsigned, unsigned, unsigned = 1, unsigned = 1) { return false; }
inline bool writeStorage(IDirect3DDevice9*, IDirect3DVertexBuffer9*, unsigned, const void*, unsigned) { return false; }
inline bool storageToTexture(IDirect3DDevice9*, IDirect3DVertexBuffer9*, unsigned, unsigned, IDirect3DBaseTexture9*, unsigned, unsigned, unsigned, unsigned) { return false; }
inline bool shareWithDraws(IDirect3DDevice9*, IDirect3DVertexBuffer9* const (&)[3], IDirect3DBaseTexture9* const (&)[3]) { return false; }
inline void setSharedText(const std::string&, const std::string&) {}

#endif

} // namespace bf2gfx11

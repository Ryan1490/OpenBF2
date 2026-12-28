// [CHOSEN, not recovered] DX12 renderer: programs that the card runs without drawing (rhi/Rhi.h, Compute), for the parts of the engine that leave their sums to it.
// Direct3D 9 and Direct3D 11 have none: whoever wants them asks cardPrograms() and does without.
#pragma once
#include <memory>
#include <string>

struct IDirect3DDevice9;
struct IDirect3DVertexBuffer9;
struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

bool cardPrograms(IDirect3DDevice9* device);

class CardProgram {
public:
    virtual ~CardProgram() = default;
};
// `text` is HLSL 5 whose entry point is "main". It reads constants (b0) and textures (t0 to t3, with s0, the nearest texel, and s1, a mean of four), and reads and
// writes buffers of makeStorage (u0 and u1). Null when it does not compile: `error` tells why. The compiled one stays in the shader cache.
std::unique_ptr<CardProgram> makeProgram(IDirect3DDevice9* device, const std::string& text, std::string& error);

// A buffer that programs write and a draw reads as vertices. Zeros at first; the processor cannot lock it.
IDirect3DVertexBuffer9* makeStorage(IDirect3DDevice9* device, unsigned bytes);

// Runs it before the next draw, `x` by `y` by `z` groups. What it reads and writes may be null, but for the first buffer.
bool runProgram(IDirect3DDevice9* device, const CardProgram& program, IDirect3DVertexBuffer9* const (&writes)[2], IDirect3DBaseTexture9* const (&reads)[4],
                const void* constants, unsigned bytes, unsigned x, unsigned y = 1, unsigned z = 1);

} // namespace bf2gfx11

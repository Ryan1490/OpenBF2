// [CHOSEN, not recovered] DX11 renderer: makes a pixel shader's input layout match a vertex shader.
// Direct3D 9 connects the two stages by semantic. Direct3D 11 connects them by register, so the pixel shader is
// compiled again behind an entry point that declares exactly the vertex shader's outputs, in the same order.
#pragma once
#include "../../Gfx/Effect/EffectData.h"
#include "../../Gfx/Effect/FxBuild.h"
#include "../../Gfx/Effect/FxParser.h"
#include <string>
#include <vector>

namespace bf2gfx11 {

// One element of a vertex shader's output signature.
struct Varying {
    std::string semantic;    // upper case without index; the position is "POSITION"
    uint32_t index = 0;
    uint32_t components = 4;
    uint32_t reg = 0, firstComponent = 0;
    bool alone = false;      // the only element of its register, but not all of it
};

// The vertex shader's outputs in signature order.
bool vertexOutputs(const bf2fx::Bytes& vertexBytecode, std::vector<Varying>& out, std::string& error);

// The 16-byte rows of constant buffer 0 (the effect's $Globals) that the compiled shader reads, from its disassembly (cb0[N] operands).
// rows: one bit per row. dynamic: some operand has a run time index, then the rows are not known and every row counts as read.
bool usedConstantRows(const bf2fx::Bytes& code, std::vector<uint32_t>& rows, bool& dynamic, std::string& error);

// What a compiled vertex shader does with the depth, which matters with a reversed depth buffer (Core/DepthMode.h): the projection gives a reversed z.
struct DepthUse {
    enum Kind {
        Straight,       // passes the z of the projection on and no more, or it cannot be told
        Otherwise,      // makes a fog, a fade or an offset of it as well, or puts a depth of its own in its place: numbers meant for the depth of Direct3D 9
        Screen,         // gives a corner on the screen, without a projection
    } kind = Straight;
    std::string matrix; // Otherwise: the one that the position comes from
};
DepthUse depthUse(const bf2fx::Bytes& vertex);
// Puts a function around the shader of `job` that sets this right where the depth buffer is reversed; elsewhere, in a shadow map, the shader stays what it is.
// Otherwise: it sees the z of Direct3D 9 wherever it looks, while its position keeps the exact reversed one, with whatever the shader does to it.
// Screen: its z is turned round. `text`: that of the effect, changed here. False: it cannot be done, and neither of the two is changed.
bool mendDepth(std::string& text, bf2fx::ShaderJob& job, const DepthUse& use, std::string& error);
// What such a shader is told in the constant buffer of slot 1. 1: the depth buffer of the pass is reversed. 0: it is not. -1: the pass has none, and only the
// projection itself can tell. The matrix of a shadow map can not: its columns for z and w have nothing to do with each other.
struct VertexTarget { float turned, unused[3]; };

// Parameter list "float4 bf2_v0 : SV_Position, ..." for `varyings`.
std::string linkParameters(const std::vector<Varying>& varyings);

// HLSL to append after the job's wrapper: an entry point "bf2_link" that takes `varyings` and calls job.entry.
bool linkWrapper(const bf2fx::src::Effect& effect, const bf2fx::ShaderJob& job, const std::vector<Varying>& varyings,
                 std::string& wrapper, std::string& error);

// Fixed function work D3D9 does after the pixel shader. It becomes part of the linked shader.
struct PostProcess {
    uint32_t alphaFunc = 0; // 0 = no alpha test, else D3DCMPFUNC
    uint32_t fog = 0;       // 0 none, 1 vertex (FOG varying), 2 linear, 3 exp, 4 exp2 (from the depth w)
    uint32_t depthStages = 0; // stages with a depth texture, which Direct3D 9 compares (DepthSamplers.h); no work after the shader
    bool turnDepth = false; // the shader writes a depth, and the depth buffer is a reversed one (Core/DepthMode.h)
    bool none() const { return !alphaFunc && !fog; }     // nothing that reads PostConstants
};
// The constant buffer (slot b1) the post process reads.
struct PostConstants { float fogColor[4]; float alphaRef, fogStart, fogEnd, fogDensity; };

// HLSL that calls `entry(varyings)` and applies `post` to its colour, as the entry point "bf2_post". `colorMember`
// is empty when the entry returns the colour itself, else the struct member that holds COLOR0 of type `returns`.
// `depthMember`: the one that holds DEPTH, for turnDepth.
std::string postWrapper(const PostProcess& post, const std::vector<Varying>& varyings, const std::string& entry,
                        const std::string& returns, const std::string& colorMember, const std::string& depthMember = std::string());

// Return type of a pixel function and the member that holds the colour (empty for a plain colour).
bool colorOutput(const bf2fx::src::Effect& effect, const bf2fx::ShaderJob& job, std::string& returns,
                 std::string& member);
// Whether a compiled pixel shader writes a depth of its own.
bool writesDepth(const bf2fx::Bytes& pixel);
// The member that holds the depth a pixel function writes. Empty: it writes none.
std::string depthOutput(const bf2fx::src::Effect& effect, const bf2fx::ShaderJob& job);

} // namespace bf2gfx11

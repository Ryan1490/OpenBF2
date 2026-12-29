// [CHOSEN, not recovered] DX11 renderer: compiles the shader jobs of the engine-independent effect builder
// (Platform/Gfx/Effect/FxBuild.h) to shader model 5 with d3dcompiler_47.
#pragma once
#include "../../Gfx/Effect/FxBuild.h"
#include "../../Gfx/Effect/FxParser.h"
#include "DepthSamplers.h"
#include "EffectText.h"
#include "Sm5Link.h"
#include <map>
#include <memory>

namespace bf2gfx11 {

// Shader model 5 stage profile for a D3D9 profile name (vs_1_1 ... ps_3_0).
enum : uint32_t { ComputeStage = 2 };       // beside bf2fx::VertexShader and bf2fx::PixelShader, for compileSm5: HLSL 5 (CardPrograms.h)
const char* sm5Profile(uint32_t stage);

// Folder for compiled byte code, so that a shader is compiled once per machine. Empty (the default) turns the
// cache off. Call before the first compile.
void setShaderCache(const std::string& folder);

// Compiles `source` (effect text plus wrapper) at `entry`. Returns false with the compiler log.
// `toRead`: nobody draws with it, it is only asked for its constants and textures. Without optimisation those are the same, and it takes a third of the time.
// `strict`: a pixel shader that keeps to the rules of IEEE, as vertex shaders do.
bool compileSm5(const std::string& source, const std::string& entry, uint32_t stage,
                bf2fx::Bytes& bytecode, std::string& error, bool toRead = false, bool strict = false);

// CardPrograms.h, setSharedText: text that goes before the one of a shader that calls `name`.
void setSharedText(const std::string& name, const std::string& text);

// Constant buffer bytes of a shader this backend reflected, from the runtime's register values.
// Shader::uniforms holds one entry per variable: kind = FX type (1 bool, 2 int, 3 float), index = byte offset in
// the buffer, count = bytes, constant = first register in Registers::f.
std::vector<uint8_t> packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers);
// Same, into `out` (its capacity is reused; the draw path packs once per draw).
void packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers, std::vector<uint8_t>& out);
// BF2_DX_FRAMEMEM: the size packConstantBuffer produces (0: the shader reads the device registers) and a pack straight into caller memory of that size.
uint32_t constantBufferSize(const bf2fx::Shader& shader);
void packConstantBufferInto(const bf2fx::Shader& shader, const std::vector<float>& registers, uint8_t* out);

// Everything needed to compile a pixel shader again for another vertex shader or post process.
struct PixelSource {
    std::shared_ptr<const std::string> text; // what the shader reads of the effect text (EffectText.h); null for an asm block
    bf2fx::ShaderJob job;
    mutable std::shared_ptr<bf2fx::src::Effect> parsed;
};
// `depth`: the samplers that read a depth texture in this link; they compare instead of returning the depth.
bool linkPixelShader(const PixelSource& source, const std::vector<Varying>& varyings, const PostProcess& post,
                     bf2fx::Bytes& linked, std::string& error, const std::vector<StageSampler>& depth = {});

// ShaderBackend for bf2fx::build. asm vertex shaders are not translated yet and report an error.
class Sm5Backend : public bf2fx::ShaderBackend {
public:
    bool compile(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                 std::string& error) override;
    bool reflect(bf2fx::Shader& shader, const std::vector<bf2fx::SamplerSlot>& samplers,
                 std::string& error) override;

    // Recompiles the pixel shader `pixel` (a blob this backend made) so that its inputs match `vertex`.
    bool link(const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, bf2fx::Bytes& linked, std::string& error);
    std::shared_ptr<const PixelSource> source(const bf2fx::Bytes& pixel) const;

private:
    bool compileJob(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                    std::string& error);
    // With a reversed depth buffer: sets a vertex shader right that does more with the depth than to pass it on (Sm5Link.h, DepthUse).
    void mendDepth(const bf2fx::ShaderJob& job, std::string& text, bf2fx::Bytes& bytecode);
    std::map<bf2fx::Bytes, std::shared_ptr<const PixelSource>> pixels_;
    std::unique_ptr<EffectText> whole_[2];                  // the text of the effect for vertex and for pixel shaders
};

} // namespace bf2gfx11

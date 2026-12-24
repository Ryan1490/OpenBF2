// [CHOSEN, not recovered] DX11 renderer: D3D12 rules for a recorded list. No graphics API here.
#include "RhiValidate.h"
#include "RhiCommandStream.h"
#include <algorithm>

namespace bf2rhi {
namespace {

struct Checker final : CommandSink {
    std::vector<std::string>& messages;
    bool ok = true;
    bool inPass = false;
    PassTargets targets = {};
    Pipeline* bound = nullptr;
    bool indices = false;
    uint32_t constantSlots[2] = {};
    Texture* textures[2][MaxTextures] = {};

    explicit Checker(std::vector<std::string>& out) : messages(out) {}

    void require(bool condition, const char* rule)
    {
        if (condition) return;
        ok = false;
        const std::string text = std::string("command list: ") + rule;
        if (std::find(messages.begin(), messages.end(), text) == messages.end()) messages.push_back(text);
    }
    bool isTarget(const Texture* t) const
    {
        if (!t) return false;
        for (uint32_t i = 0; i < targets.colorCount; ++i)
            if (targets.color[i].texture == t) return true;
        return targets.depth == t;
    }
    void checkDraw()
    {
        require(inPass, "draw outside a pass");
        require(bound != nullptr, "draw without a pipeline");
        if (!bound || !inPass) return;
        for (uint32_t i = 0; i < MaxTargets; ++i) {
            const Texture* t = i < targets.colorCount ? targets.color[i].texture : nullptr;
            require(bound->colorFormats[i] == (t ? t->format : Format::Unknown),
                    "pipeline colour formats differ from the pass");
        }
        require(bound->depthFormat == (targets.depth ? targets.depth->format : Format::Unknown),
                "pipeline depth format differs from the pass");
        require((bound->vertexBindings.constants & ~constantSlots[0]) == 0, "vertex shader constants not set");
        require((bound->pixelBindings.constants & ~constantSlots[1]) == 0, "pixel shader constants not set");
        for (uint32_t stage = 0; stage < 2; ++stage)
            for (uint32_t i = 0; i < MaxTextures; ++i)
                require(!isTarget(textures[stage][i]), "a target of the pass is bound for sampling");
    }

    void beginPass(const PassTargets& pass) override
    {
        inPass = true;
        targets = pass;
        for (auto& stage : textures)
            for (Texture*& t : stage) t = nullptr;
        for (uint32_t i = 0; i < pass.colorCount; ++i)
            require(!pass.color[i].texture || (pass.color[i].texture->usage & (UsageRenderTarget | UsagePresent)),
                    "colour target without render target usage");
        require(!pass.depth || (pass.depth->usage & UsageDepthStencil), "depth target without depth usage");
    }
    void endPass() override
    {
        inPass = false;
        targets = PassTargets();
    }
    void viewport(const Viewport&) override {}
    void scissor(const Rect&) override {}
    void clear(uint32_t, const float*, float, uint8_t) override { require(inPass, "clear outside a pass"); }
    void pipeline(Pipeline* p) override { bound = p; }
    void stencilReference(uint8_t) override {}
    void blendFactor(const float*) override {}
    void vertexBuffer(uint32_t stream, Buffer*, uint32_t, uint32_t) override
    {
        require(stream <= MaxStreams, "vertex stream out of range");
    }
    void indexBuffer(Buffer* b, bool, uint32_t) override { indices = b != nullptr; }
    void constants(Stage stage, uint32_t slot, const void*, uint32_t size) override
    {
        require(slot < MaxConstantSlots, "constant slot out of range");
        if (slot < MaxConstantSlots && size) constantSlots[static_cast<int>(stage)] |= 1u << slot;
    }
    void texture(Stage stage, uint32_t slot, Texture* t) override
    {
        require(slot < MaxTextures, "texture slot out of range");
        if (slot >= MaxTextures) return;
        require(!t || (t->usage & UsageSampled), "texture without sampled usage is bound");
        textures[static_cast<int>(stage)][slot] = t;
    }
    void sampler(Stage, uint32_t slot, Sampler*) override { require(slot < MaxTextures, "sampler slot out of range"); }
    void draw(uint32_t, uint32_t) override { checkDraw(); }
    void drawIndexed(uint32_t, uint32_t, int32_t, uint32_t) override
    {
        require(indices, "indexed draw without an index buffer");
        checkDraw();
    }
    void updateBuffer(Buffer* b, uint32_t offset, const void*, uint32_t size, bool) override
    {
        require(b && offset + size <= b->size, "buffer update out of range");
        require(!inPass || (b && b->dynamic), "static buffer updated inside a pass");
    }
    void updateTexture(Texture*, const Region&, const void*, uint32_t, uint32_t) override
    {
        require(!inPass, "texture update inside a pass");
    }
    void copyTexture(Texture* to, const Region&, Texture* from, const Region&) override
    {
        require(!inPass, "copy inside a pass");
        require(to && from && to != from, "copy needs two different textures");
    }
    void beginQuery(Query*) override {}
    void endQuery(Query*) override {}
};

} // namespace

bool validate(const CommandList& list, std::vector<std::string>& messages)
{
    Checker checker(messages);
    checker.require(replay(list, checker), "unknown command");
    return checker.ok;
}

} // namespace bf2rhi

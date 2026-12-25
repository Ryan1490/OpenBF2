// [CHOSEN, not recovered] DX11 renderer: shaders for the fixed function pipeline, image blits and the registry of
// compiled shaders. Covers what the engine uses: transformed or pretransformed vertices and the texture stage
// combiners. Fixed function lighting and texture coordinate generation are not implemented.
#include "D9Device.h"
#include <algorithm>
#include <cstring>
#include <mutex>

namespace bf2d9 {

// ------------------------------------------------------------------------------------------------ compiled shaders

namespace {

std::mutex g_compiledMutex;
std::map<bf2fx::Bytes, std::shared_ptr<const bf2gfx11::PixelSource>> g_compiled;

} // namespace

void registerCompiled(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source)
{
    std::lock_guard<std::mutex> lock(g_compiledMutex);
    g_compiled[code] = std::move(source);
}

bool findCompiled(const DWORD* function, bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource>& source)
{
    // a DXBC container carries its size in the seventh word
    if (function[0] != MAKEFOURCC('D', 'X', 'B', 'C')) return false;
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(function);
    code.assign(bytes, bytes + function[6]);
    std::lock_guard<std::mutex> lock(g_compiledMutex);
    const auto found = g_compiled.find(code);
    source = found == g_compiled.end() ? nullptr : found->second;
    return true;
}

// ------------------------------------------------------------------------------------------------ fixed function

namespace {

bool hasUsage(const VertexDeclaration& d, BYTE usage, BYTE index)
{
    return std::any_of(d.elements.begin(), d.elements.end(), [&](const D3DVERTEXELEMENT9& e) {
        return e.Usage == usage && e.UsageIndex == index;
    });
}

std::string number(uint32_t v) { return std::to_string(v); }

D3DMATRIX multiply(const D3DMATRIX& a, const D3DMATRIX& b)
{
    D3DMATRIX out;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c] + a.m[r][2] * b.m[2][c] + a.m[r][3] * b.m[3][c];
    return out;
}

// One texture stage argument as an HLSL float4.
std::string argument(DWORD arg, uint32_t stage)
{
    std::string v;
    switch (arg & D3DTA_SELECTMASK) {
    case D3DTA_DIFFUSE: v = "diffuse"; break;
    case D3DTA_CURRENT: v = "current"; break;
    case D3DTA_TEXTURE: v = "texel"; break;
    case D3DTA_TFACTOR: v = "bf2_tfactor"; break;
    case D3DTA_SPECULAR: v = "specular"; break;
    case D3DTA_TEMP: v = "temp"; break;
    case D3DTA_CONSTANT: v = "bf2_stage[" + number(stage) + "]"; break;
    default: v = "current"; break;
    }
    if (arg & D3DTA_ALPHAREPLICATE) v += ".wwww";
    if (arg & D3DTA_COMPLEMENT) v = "(1 - " + v + ")";
    return v;
}

// The combiner result of one operation for the components `mask` (".xyz" or ".w").
std::string operation(DWORD op, const std::string& a0, const std::string& a1, const std::string& a2, const char* mask)
{
    const std::string x = a0 + mask, y = a1 + mask, z = a2 + mask;
    const std::string alpha = a1; // blend factors come from the alpha of a source
    switch (op) {
    case D3DTOP_SELECTARG1: return x;
    case D3DTOP_SELECTARG2: return y;
    case D3DTOP_MODULATE: return x + " * " + y;
    case D3DTOP_MODULATE2X: return x + " * " + y + " * 2";
    case D3DTOP_MODULATE4X: return x + " * " + y + " * 4";
    case D3DTOP_ADD: return x + " + " + y;
    case D3DTOP_ADDSIGNED: return x + " + " + y + " - 0.5";
    case D3DTOP_ADDSIGNED2X: return "(" + x + " + " + y + " - 0.5) * 2";
    case D3DTOP_SUBTRACT: return x + " - " + y;
    case D3DTOP_ADDSMOOTH: return x + " + " + y + " - " + x + " * " + y;
    case D3DTOP_BLENDDIFFUSEALPHA: return "lerp(" + y + ", " + x + ", diffuse.w)";
    case D3DTOP_BLENDTEXTUREALPHA: return "lerp(" + y + ", " + x + ", texel.w)";
    case D3DTOP_BLENDFACTORALPHA: return "lerp(" + y + ", " + x + ", bf2_tfactor.w)";
    case D3DTOP_BLENDCURRENTALPHA: return "lerp(" + y + ", " + x + ", current.w)";
    case D3DTOP_BLENDTEXTUREALPHAPM: return x + " + " + y + " * (1 - texel.w)";
    case D3DTOP_DOTPRODUCT3: return "dot(" + a0 + ".xyz - 0.5, " + a1 + ".xyz - 0.5) * 4";
    case D3DTOP_MULTIPLYADD: return z + " + " + x + " * " + y; // D3D9: arg1 * arg2 + arg0
    case D3DTOP_LERP: return "lerp(" + y + ", " + x + ", " + z + ")";
    default: return std::string();
    }
}

} // namespace

VertexShader* Device::fixedVertex(const VertexDeclaration& declaration)
{
    const bool transformed = hasUsage(declaration, D3DDECLUSAGE_POSITIONT, 0);
    const bool diffuse = hasUsage(declaration, D3DDECLUSAGE_COLOR, 0);
    const bool specular = hasUsage(declaration, D3DDECLUSAGE_COLOR, 1);
    if (!transformed && state.render[D3DRS_LIGHTING] && hasUsage(declaration, D3DDECLUSAGE_NORMAL, 0))
        stub("fixed function lighting");

    std::string key = number(transformed) + number(diffuse) + number(specular);
    std::string inputs = "float4 position : POSITION0";
    std::string outputs = "    float4 position : POSITION;\n    float4 diffuse : COLOR0;\n"
                          "    float4 specular : COLOR1;\n";
    std::string body;
    if (diffuse) inputs += ", float4 diffuse : COLOR0";
    if (specular) inputs += ", float4 specular : COLOR1";
    body += std::string("    o.diffuse = ") + (diffuse ? "diffuse" : "1") + ";\n";
    body += std::string("    o.specular = ") + (specular ? "specular" : "0") + ";\n";

    // Without a pixel shader only the stages that are on count. A pixel shader has no stages: it reads every set that the vertices have.
    const bool programmed = state.pixelShader != nullptr;
    bool used[8] = {};
    for (uint32_t stages = 0; stages < 8 && (programmed || state.stage[stages][D3DTSS_COLOROP] != D3DTOP_DISABLE); ++stages) {
        const DWORD index = state.stage[stages][D3DTSS_TEXCOORDINDEX];
        if (index >> 16) stub("fixed function texture coordinate generation");
        const uint32_t set = index & 7;
        const DWORD flags = state.stage[stages][D3DTSS_TEXTURETRANSFORMFLAGS];
        const std::string uv = "uv" + number(set);
        if (!used[set] && hasUsage(declaration, D3DDECLUSAGE_TEXCOORD, static_cast<BYTE>(set)))
            inputs += ", float4 " + uv + " : TEXCOORD" + number(set);
        used[set] = true;
        const bool present = hasUsage(declaration, D3DDECLUSAGE_TEXCOORD, static_cast<BYTE>(set));
        if (programmed && !present) continue;
        std::string source = present ? uv : "float4(0, 0, 0, 1)";
        outputs += "    float4 t" + number(stages) + " : TEXCOORD" + number(stages) + ";\n";
        if ((flags & 0xFF) != D3DTTFF_DISABLE && !transformed) {
            // a two component coordinate is padded with 1 before the matrix
            source = "mul(float4(" + source + ".xy, 1, 0), bf2_texture[" + number(stages) + "])";
            if (flags & D3DTTFF_PROJECTED) {
                const uint32_t count = flags & 0xFF;
                const std::string last = count == 2 ? ".y" : count == 3 ? ".z" : ".w";
                source += " / (" + source + ")" + last;
            }
        }
        body += "    o.t" + number(stages) + " = " + source + ";\n";
        key += "," + number(stages) + "=" + number(set) + ":" + number(flags) + (present ? "" : "n");
    }

    VertexShader*& shader = fixedVertex_[key];
    if (!shader) {
        std::string hlsl = "cbuffer BF2Fixed : register(b0) { row_major float4x4 bf2_transform; "
                           "float4 bf2_viewport; row_major float4x4 bf2_texture[8]; };\n"
                           "cbuffer BF2Target : register(b1) { float bf2_turned; };\n";      // VertexTarget (Sm5Link.h)
        hlsl += "struct Output {\n" + outputs + "};\n";
        hlsl += "Output main(" + inputs + ")\n{\n    Output o;\n";
        if (transformed) {
            // screen coordinates back to clip space; rhw keeps perspective correct interpolation
            hlsl += "    float w = position.w != 0 ? 1 / position.w : 1;\n"
                    "    float2 n = (position.xy - bf2_viewport.xy) / bf2_viewport.zw;\n"
                    "    o.position = float4(n.x * 2 - 1, 1 - n.y * 2, position.z + saturate(bf2_turned) * (1 - 2 * position.z), 1) * w;\n";
        } else {
            hlsl += "    o.position = mul(float4(position.xyz, 1), bf2_transform);\n";
        }
        hlsl += body + "    return o;\n}\n";
        bf2fx::Bytes code;
        std::string error;
        if (!bf2gfx11::compileSm5(hlsl, "main", bf2fx::VertexShader, code, error)) {
            log("fixed function vertex shader: %s", error.c_str());
            return nullptr;
        }
        shader = createVertex(code);
        if (!shader) return nullptr;
        shader->effectConstants = true;
    }

    struct Constants { D3DMATRIX transform; float viewport[4]; D3DMATRIX texture[8]; } c = {};
    D3DMATRIX world, view, projection;
    GetTransform(D3DTS_WORLDMATRIX(0), &world);
    GetTransform(D3DTS_VIEW, &view);
    GetTransform(D3DTS_PROJECTION, &projection);
    c.transform = multiply(multiply(world, view), projection);
    c.viewport[0] = static_cast<float>(state.viewport.X);
    c.viewport[1] = static_cast<float>(state.viewport.Y);
    c.viewport[2] = static_cast<float>(std::max<DWORD>(1, state.viewport.Width));
    c.viewport[3] = static_cast<float>(std::max<DWORD>(1, state.viewport.Height));
    for (uint32_t i = 0; i < 8; ++i) GetTransform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + i), &c.texture[i]);
    shader->constants.assign(reinterpret_cast<const uint8_t*>(&c), reinterpret_cast<const uint8_t*>(&c) + sizeof c);
    shader->constantsWritten = 0;       // compared
    return shader;
}

PixelShader* Device::fixedPixel()
{
    std::string key, body, inputs = "float4 diffuse : COLOR0, float4 specular : COLOR1";
    std::string samplers;
    for (uint32_t i = 0; i < 8; ++i) {
        const DWORD (&s)[33] = state.stage[i];
        DWORD colorOp = s[D3DTSS_COLOROP];
        if (colorOp == D3DTOP_DISABLE) break;
        const bool bound = state.textures[i] != nullptr;
        DWORD alphaOp = s[D3DTSS_ALPHAOP];
        DWORD colorArgs[3] = { s[D3DTSS_COLORARG1], s[D3DTSS_COLORARG2], s[D3DTSS_COLORARG0] };
        DWORD alphaArgs[3] = { s[D3DTSS_ALPHAARG1], s[D3DTSS_ALPHAARG2], s[D3DTSS_ALPHAARG0] };
        // D3D9 passes the current colour on when a stage reads a texture that is not bound
        if (!bound && ((colorArgs[0] & D3DTA_SELECTMASK) == D3DTA_TEXTURE && colorOp != D3DTOP_SELECTARG2)) {
            colorOp = D3DTOP_SELECTARG1;
            colorArgs[0] = D3DTA_CURRENT;
        }
        if (!bound && ((alphaArgs[0] & D3DTA_SELECTMASK) == D3DTA_TEXTURE && alphaOp != D3DTOP_SELECTARG2)) {
            alphaOp = D3DTOP_SELECTARG1;
            alphaArgs[0] = D3DTA_CURRENT;
        }
        const std::string n = number(i);
        inputs += ", float4 uv" + n + " : TEXCOORD" + n;
        body += "    {\n";
        if (bound) {
            samplers += "sampler2D bf2_ff" + n + " : register(s" + n + ");\n";
            body += "    float4 texel = tex2D(bf2_ff" + n + ", uv" + n + ".xy);\n";
        } else {
            body += "    float4 texel = float4(0, 0, 0, 1);\n";
        }
        std::string color[3], alpha[3];
        for (int a = 0; a < 3; ++a) {
            color[a] = argument(colorArgs[a], i);
            alpha[a] = argument(alphaArgs[a], i);
        }
        // arguments are ordered arg1, arg2, arg0
        std::string rgb = operation(colorOp, color[0], color[1], color[2], ".xyz");
        if (rgb.empty()) {
            stub("fixed function texture operation");
            rgb = "current.xyz";
        }
        std::string a = alphaOp == D3DTOP_DISABLE ? std::string("current.w")
                                                  : operation(alphaOp, alpha[0], alpha[1], alpha[2], ".w");
        if (a.empty()) a = "current.w";
        const char* result = s[D3DTSS_RESULTARG] == D3DTA_TEMP ? "temp" : "current";
        body += "    float3 c = " + rgb + ";\n";
        body += "    float a = " + (colorOp == D3DTOP_DOTPRODUCT3 ? std::string("c.x") : a) + ";\n";
        body += std::string("    ") + result + " = saturate(float4(c, a));\n    }\n";
        key += number(colorOp) + "," + number(alphaOp) + "," + number(bound) + "," + number(s[D3DTSS_RESULTARG]);
        for (int k = 0; k < 3; ++k) key += "," + number(colorArgs[k]) + "," + number(alphaArgs[k]);
        key += ";";
    }

    PixelShader*& shader = fixedPixel_[key];
    if (!shader) {
        auto source = std::make_shared<bf2gfx11::PixelSource>();
        source->job.stage = bf2fx::PixelShader;
        source->job.profile = "ps_2_0";
        source->job.function = source->job.entry = "bf2_fixed";
        std::string text = "uniform float4 bf2_tfactor : register(c0);\nuniform float4 bf2_stage[8] : register(c1);\n";
        text += samplers + "float4 bf2_fixed(" + inputs + ") : COLOR\n{\n";
        text += "    float4 current = diffuse;\n    float4 temp = 0;\n" + body + "    return current;\n}\n";
        source->text = std::make_shared<std::string>(text);
        shader = createPixel(bf2fx::Bytes(), source);
        shader->effectConstants = true;
    }

    float constants[9][4] = {};
    auto color = [](DWORD v, float* out) {
        out[0] = ((v >> 16) & 255) / 255.0f;
        out[1] = ((v >> 8) & 255) / 255.0f;
        out[2] = (v & 255) / 255.0f;
        out[3] = (v >> 24) / 255.0f;
    };
    color(state.render[D3DRS_TEXTUREFACTOR], constants[0]);
    for (uint32_t i = 0; i < 8; ++i) color(state.stage[i][D3DTSS_CONSTANT], constants[1 + i]);
    shader->constants.assign(reinterpret_cast<const uint8_t*>(constants),
                             reinterpret_cast<const uint8_t*>(constants) + sizeof constants);
    shader->constantsWritten = 0;       // compared
    return shader;
}

// ------------------------------------------------------------------------------------------------ blit

// StretchRect between different sizes or formats: a quad that reads the source.
bool Device::blit(const ImageRef& from, uint32_t fromSub, const RECT& fromRect, Target& to, const RECT& toRect,
                  bool linear)
{
    if (!(to.image->texture->usage & bf2rhi::UsageRenderTarget) || from->faces != 1) {
        stub("IDirect3DDevice9::StretchRect (target is not a render target, or a cube source)");
        return false;
    }
    static const char* kSource =
        "cbuffer C : register(b0) { float4 uvRect; float4 level; };\n"
        "struct V { float4 position : SV_Position; float2 uv : TEXCOORD0; };\n"
        "V vs(uint id : SV_VertexID) { V o; float2 c = float2(id & 1, id >> 1);\n"
        "  o.position = float4(c.x * 2 - 1, 1 - c.y * 2, 0, 1); o.uv = uvRect.xy + c * uvRect.zw; return o; }\n"
        "Texture2D t : register(t0); SamplerState s : register(s0);\n"
        "float4 ps(V i) : SV_Target { float4 c = t.SampleLevel(s, i.uv, level.x); return float4(c.rgb, level.y > 0 ? 1 : c.a); }\n";     // level.y: a target without an alpha
    if (!blitVertex_) {
        bf2fx::Bytes vs, ps;
        std::string error;
        if (!bf2gfx11::compileSm5(kSource, "vs", bf2fx::VertexShader, vs, error) ||
            !bf2gfx11::compileSm5(kSource, "ps", bf2fx::PixelShader, ps, error)) {
            log("blit shader: %s", error.c_str());
            return false;
        }
        blitVertex_ = gpuRef_->createShader(bf2rhi::Stage::Vertex, vs.data(), vs.size());
        blitPixel_ = gpuRef_->createShader(bf2rhi::Stage::Pixel, ps.data(), ps.size());
        for (int i = 0; i < 2; ++i) {
            bf2rhi::SamplerState s;
            s.min = s.mag = i ? bf2rhi::Filter::Linear : bf2rhi::Filter::Point;
            s.u = s.v = s.w = bf2rhi::Address::Clamp;
            blitSampler_[i] = gpuRef_->createSampler(s);
        }
    }
    bf2rhi::PipelineDesc d;
    d.vertex = blitVertex_;
    d.pixel = blitPixel_;
    d.topology = bf2rhi::Topology::TriangleStrip;
    d.raster.cull = bf2rhi::Cull::None;
    d.depth.test = d.depth.write = false;
    d.colorFormats[0] = to.image->texture->format;
    bf2rhi::PipelineRef pipeline;
    { std::lock_guard<std::mutex> lock(pipelineMutex_); pipeline = pipelines_.get(*gpuRef_, d); }
    if (!pipeline) return false;
    const Level& source = from->data[fromSub];
    const float constants[8] = {
        static_cast<float>(fromRect.left) / source.width, static_cast<float>(fromRect.top) / source.height,
        static_cast<float>(fromRect.right - fromRect.left) / source.width,
        static_cast<float>(fromRect.bottom - fromRect.top) / source.height,
        static_cast<float>(fromSub % from->levels), to.image->d3dFormat == D3DFMT_X8R8G8B8 ? 1.0f : 0.0f, 0, 0 };
    bf2rhi::PassDesc pass;
    pass.colorCount = 1;
    pass.color[0].texture = to.image->texture;
    pass.color[0].face = to.face;
    pass.color[0].level = to.level;
    usePass(pass);
    bf2rhi::Viewport v;
    v.x = static_cast<float>(toRect.left);
    v.y = static_cast<float>(toRect.top);
    v.width = static_cast<float>(toRect.right - toRect.left);
    v.height = static_cast<float>(toRect.bottom - toRect.top);
    invalidateEmitted();   // the blit writes its own state into the list
    list_.setViewport(v);
    list_.setPipeline(pipeline);
    list_.setConstants(bf2rhi::Stage::Vertex, 0, constants, sizeof constants);
    list_.setConstants(bf2rhi::Stage::Pixel, 0, constants, sizeof constants);
    list_.setTexture(bf2rhi::Stage::Pixel, 0, from->texture);
    list_.setSampler(bf2rhi::Stage::Pixel, 0, blitSampler_[linear ? 1 : 0]);
    list_.draw(4, 0);
    list_.setTexture(bf2rhi::Stage::Pixel, 0, nullptr);
    return true;
}

} // namespace bf2d9

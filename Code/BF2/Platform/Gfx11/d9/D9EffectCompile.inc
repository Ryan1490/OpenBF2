// [CHOSEN, not recovered] DX11 renderer: the compile route of the effect facade (Platform/Gfx/Metal/Effect.cpp,
// included here by D9Effect.cpp). It stands in for the native MojoShader route: preprocess with d3dcompiler_47,
// build with the SM5 backend, and register every shader so the layer's device can create it.

// What CompileEffect returns: this marker and the preprocessed effect text. D3DXCreateEffect compiles it again.
const char kEnvelope[8] = { 'B', 'F', '2', 'F', 'X', '1', '1', '\0' };

struct IncludeForPreprocess final : ID3DInclude {
    ID3DXInclude* include;
    explicit IncludeForPreprocess(ID3DXInclude* i) : include(i) {}
    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE kind, LPCSTR name, LPCVOID parent, LPCVOID* data,
                                   UINT* bytes) override
    {
        return include ? include->Open(D3DXINCLUDE_TYPE(kind), name, parent, data, bytes) : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID data) override { return include ? include->Close(data) : E_FAIL; }
};

bool preprocess(const char* source, std::size_t size, const D3DXMACRO* macros, ID3DXInclude* include,
                std::string& text, std::string& log)
{
    // D3DXMACRO and D3D_SHADER_MACRO are the same pair of strings.
    static_assert(sizeof(D3DXMACRO) == sizeof(D3D_SHADER_MACRO), "macro layout");
    IncludeForPreprocess includes(include);
    // The engine passes the length with the terminating NUL of the text; a NUL inside the text would reach the
    // parser as a stray token ("Expected identifier near ''" at the last line of the .mfx metadata files).
    size = static_cast<std::size_t>(static_cast<const char*>(std::memchr(source, 0, size)) ? static_cast<const char*>(std::memchr(source, 0, size)) - source : size);
    Microsoft::WRL::ComPtr<ID3DBlob> out, errors;
    const HRESULT hr = D3DPreprocess(source, size, "effect", reinterpret_cast<const D3D_SHADER_MACRO*>(macros),
                                     &includes, out.GetAddressOf(), errors.GetAddressOf());
    if (errors) log.assign(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize());
    if (FAILED(hr) || !out) return false;
    text.assign(static_cast<const char*>(out->GetBufferPointer()), out->GetBufferSize());
    text.erase(std::remove(text.begin(), text.end(), '\0'), text.end());
    return true;
}

// Names where a parse error is: the effect file of the last #line before it and the lines around it.
std::string parseContext(const std::string& text, const std::string& error)
{
    const std::size_t at = error.find("line ");
    if (at == std::string::npos) return std::string();
    const int target = std::atoi(error.c_str() + at + 5);
    std::vector<std::string> lines;
    for (std::size_t from = 0; from <= text.size();) {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        lines.push_back(text.substr(from, to - from));
        from = to + 1;
    }
    std::string file = "?", out;
    char head[160];
    for (int i = 0; i < target && i < static_cast<int>(lines.size()); ++i) {
        const std::string& l = lines[i];
        if (l.compare(0, 5, "#line") == 0) {
            const std::size_t q = l.find('"');
            if (q != std::string::npos) file = l.substr(q + 1, l.rfind('"') - q - 1);
        }
    }
    std::snprintf(head, sizeof head, "\n  effect file %s, %u bytes of text, %u lines\n", file.c_str(),
                  static_cast<unsigned>(text.size()), static_cast<unsigned>(lines.size()));
    out = head;
    for (int i = std::max(0, target - 3); i < target + 1 && i < static_cast<int>(lines.size()); ++i)
        out += "  | " + lines[i].substr(0, 100) + "\n";
    return out;
}

// [CHOSEN, not recovered] See linkPassesToo in Switch.h. The states of a pass say which links its first draw asks for; where they come from a parameter,
// the ones StateManager starts with are taken (alpha function "greater", no fog), and an alpha test that a parameter turns on gets both links: meshes of
// both kinds share the pass. So does one that the pass leaves as the pass before has set it. A wrong guess costs one compile here and one at the draw.
// `apart`: an effect that the game's thread compiles. Threads take one link each, and a pass that always tests gets one without too, for
// Device::alphaCovers draws the grass that way. The driver of the card then gets the vertex and the pixel shader ahead as well (bf2d9::warmPipeline).
std::vector<std::function<void()>> linksOf(const bf2fx::Description& d, const bf2gfx11::Sm5Backend& backend, bool apart)
{
    enum : std::uint32_t { AlphaTestEnable = 4, AlphaFunc = 11, FogEnable = 14, FogTableMode = 17, VertexShaderState = 146, PixelShaderState = 147,
                           SamplerState = 178 };
    std::vector<std::function<void()>> links, last;
    std::map<std::uint32_t, const bf2fx::Shader*> shaders;
    for (const bf2fx::Shader& s : d.shaders)
        if (!s.selectorKind && !s.bytecode.empty()) shaders.emplace(s.object, &s);
    for (const bf2fx::Shader& s : d.shaders) {                          // VertexShader = (RoadVertices): the one in that parameter
        if (s.selectorKind != 2 || s.selectorParameter >= d.parameters.size()) continue;
        const bf2fx::Words& held = d.parameters[s.selectorParameter].value.words;
        const auto shader = s.selectorElement < held.size() ? shaders.find(held[s.selectorElement]) : shaders.end();
        if (shader != shaders.end()) shaders.emplace(s.object, shader->second);
    }
    struct Link {
        std::shared_ptr<bf2gfx11::PixelSource> own;
        std::vector<bf2gfx11::Varying> varyings;
        bf2gfx11::PostProcess post;
        std::vector<bf2gfx11::StageSampler> maps;
        std::vector<std::shared_ptr<const bf2fx::Bytes>> vertices;      // whose outputs these are
    };
    std::map<std::string, std::shared_ptr<Link>> done;
    // The first link of a source parses it (`parsed`), and the draws have the registered one: a copy for the thread that makes all of these, or one each.
    std::map<const bf2gfx11::PixelSource*, std::shared_ptr<bf2gfx11::PixelSource>> copies;
    std::map<const bf2fx::Shader*, std::shared_ptr<const bf2fx::Bytes>> codes;
    const bool warm = bf2d9::warmsPipelines();
    for (const bf2fx::Technique& technique : d.techniques) {
        bool left = false;                                              // the alpha test, as the pass before leaves it
        for (const bf2fx::Pass& pass : technique.passes) {
            const bf2fx::Shader* stage[2] = { nullptr, nullptr };
            std::uint32_t alphaTest = 0, alphaFunc = D3DCMP_GREATER, fog = 0, fogTable = 0;
            bool alphaAsked = left;                                     // by a parameter, or by that pass
            std::vector<bf2gfx11::StageSampler> maps;                   // the samplers that get a shadow map: the game's and the engine's own
            for (const bf2fx::State& s : pass.states) {
                if (s.id == SamplerState && (s.value.reference == "ShadowMapSampler" || s.value.type.name == "ShadowMapSampler"))
                    maps.push_back({ "bf2_s" + std::to_string(s.index), s.index });     // of an asm block (Ps1Translate.h)
                if (s.id == AlphaTestEnable) alphaAsked = s.value.words.empty();
                if (s.value.words.empty()) continue;
                const std::uint32_t word = s.value.words[0];
                const auto shader = s.id == VertexShaderState || s.id == PixelShaderState ? shaders.find(word) : shaders.end();
                if (shader != shaders.end()) stage[s.id == PixelShaderState] = shader->second;
                if (s.id == AlphaTestEnable) alphaTest = word;
                if (s.id == AlphaFunc) alphaFunc = word;
                if (s.id == FogEnable) fog = word;
                if (s.id == FogTableMode) fogTable = word;
            }
            left = alphaTest != 0 || alphaAsked;
            if (!stage[0] || !stage[1]) continue;
            std::shared_ptr<const bf2fx::Bytes>& vertex = codes[stage[0]];
            if (warm && !vertex) vertex = std::make_shared<const bf2fx::Bytes>(stage[0]->bytecode);
            const std::shared_ptr<const bf2gfx11::PixelSource> source = backend.source(stage[1]->bytecode);
            std::vector<bf2gfx11::Varying> varyings;
            std::string error;
            if (!source || !bf2gfx11::vertexOutputs(stage[0]->bytecode, varyings, error)) continue;
            bf2gfx11::PostProcess post;
            if (fog && source->job.profile.compare(0, 4, "ps_3") != 0)
                post.fog = fogTable == D3DFOG_LINEAR ? 2 : fogTable == D3DFOG_EXP ? 3 : fogTable == D3DFOG_EXP2 ? 4 : 1;
            post.turnDepth = bf2depth::reversed() && bf2gfx11::writesDepth(stage[1]->bytecode);
            if (source->job.asmText.empty()) maps.clear();
            for (const bf2fx::Binding& b : stage[1]->bindings)
                if (b.set == 3 && (b.type.name == "ShadowMapSampler" || b.type.name == "SunNearMap" || b.type.name == "SunFarMap" ||
                                   b.type.name == "SunLevelMap"))
                    maps.push_back({ b.type.name, b.index });
            for (const bool test : { alphaTest != 0, alphaTest != 0 ? !apart : alphaAsked }) {
                post.alphaFunc = test && alphaFunc != D3DCMP_ALWAYS ? alphaFunc : 0;
                std::string key = bf2gfx11::linkParameters(varyings) + '|' + std::to_string(post.alphaFunc) + ',' + std::to_string(post.fog) + '|';
                key.append(reinterpret_cast<const char*>(stage[1]->bytecode.data()), stage[1]->bytecode.size());
                std::shared_ptr<Link>& link = done[std::move(key)];
                const bool known = link != nullptr;
                if (!known) link = std::make_shared<Link>();
                if (vertex && std::find(link->vertices.begin(), link->vertices.end(), vertex) == link->vertices.end()) link->vertices.push_back(vertex);
                if (known) continue;
                link->varyings = varyings;
                link->post = post;
                link->maps = maps;
                if (!apart) link->own = copies[source.get()];
                if (!link->own) {
                    link->own = std::make_shared<bf2gfx11::PixelSource>();
                    link->own->text = source->text;
                    link->own->job = source->job;
                    if (!apart) copies[source.get()] = link->own;
                }
                (alphaTest != 0 && !test ? last : links).push_back([link] {
                    bf2fx::Bytes linked;
                    std::string refused;
                    if (bf2gfx11::linkPixelShader(*link->own, link->varyings, link->post, linked, refused, link->maps) && !link->vertices.empty()) {
                        const auto pixel = std::make_shared<const bf2fx::Bytes>(std::move(linked));
                        for (const auto& code : link->vertices) bf2d9::warmPipeline(code, pixel);
                    }
                    static const bool said = std::getenv("BF2_DX_LINKLOG") != nullptr;
                    if (!said) return;
                    unsigned stages = 0;
                    for (const bf2gfx11::StageSampler& s : link->maps) stages |= 1u << s.stage;
                    bf2d9::log("ahead %s %s: alpha %u fog %u depth 0x%x", link->own->job.function.c_str(), link->own->job.profile.c_str(), link->post.alphaFunc, link->post.fog,
                               stages);
                });
            }
        }
    }
    links.insert(links.end(), last.begin(), last.end());
    return links;
}

HRESULT loadEntry(const char* api, LPCVOID source, UINT size, const D3DXMACRO* macros, ID3DXInclude* include,
                  DWORD, bf2fx::Entry& entry, ID3DXBuffer** errors, Deferred&)
{
    if (errors) *errors = nullptr;
    const bool compiler = std::strcmp(api, "D3DXCreateEffectCompiler") == 0;
    const char* bytes = static_cast<const char*>(source);
    std::string text, log;
    bool ok = true;
    const bool made = size >= sizeof kEnvelope && !std::memcmp(bytes, kEnvelope, sizeof kEnvelope);         // by CompileEffect
    if (made) {
        text.assign(bytes + sizeof kEnvelope, size - sizeof kEnvelope);
    } else if (size >= 4 && static_cast<unsigned char>(bytes[2]) == 0xFF && static_cast<unsigned char>(bytes[3]) == 0xFE) {
        // a Direct3D 9 compiled effect (fx_2_0), for example from a cache the D3D9 renderer wrote
        ok = false;
        log = "compiled D3D9 effects cannot be loaded by the D3D11 renderer";
    } else {
        ok = preprocess(bytes, size, macros, include, text, log);
    }
    if (ok) {
        bf2gfx11::Sm5Backend backend;
        std::string error;
        ok = bf2fx::build(text, backend, entry.description, error, nullptr);
        if (!ok && error == "There were no techniques") {
            // The .mfx metadata files (RaShaderBM/SM/STM): D3DXCreateEffectCompiler parses them for reflection
            // and CompileEffect fails. The engine reads its shader bit names from this record; without it the
            // first mesh aborts with "Couldn't find shader bits".
            bf2fx::BuildReport reflection;
            reflection.allowNoTechniques = true;
            entry.description = bf2fx::Description();
            if (bf2fx::build(text, backend, entry.description, error, &reflection)) {
                entry.kind = bf2fx::ReflectionOnlyEntry;
                entry.compileResult = static_cast<std::uint32_t>(kCompileFailure);
                entry.log = "There were no techniques\n";
                return failAsD3dx(entry, compiler, errors);
            }
        }
        if (ok) {
            for (const bf2fx::Shader& shader : entry.description.shaders)
                if (!shader.selectorKind && !shader.bytecode.empty())
                    bf2d9::registerCompiled(shader.bytecode, shader.stage == bf2fx::PixelShader
                                                                 ? backend.source(shader.bytecode)
                                                                 : nullptr);
            if (!made) {
                std::vector<std::function<void()>> links = linksOf(entry.description, backend, !bf2gfx11::g_linkPasses);
                if (bf2gfx11::g_linkPasses) for (const std::function<void()>& link : links) link();
                else bf2gfx11::linksAhead().add(std::move(links));
            }
            entry.fx2.assign(kEnvelope, kEnvelope + sizeof kEnvelope);
            entry.fx2.insert(entry.fx2.end(), text.begin(), text.end());
        } else {
            log = error + parseContext(text, error);
        }
    }
    if (ok) return D3D_OK;
    bf2d9::log("%s: %s", api, log.c_str());
    // D3DX creates a compiler for a source it can parse; CompileEffect then reports the failure.
    entry = {};
    entry.kind = bf2fx::RefusedEntry;
    entry.compileResult = static_cast<std::uint32_t>(kCompileFailure);
    entry.log = log;
    return failAsD3dx(entry, compiler, errors);
}

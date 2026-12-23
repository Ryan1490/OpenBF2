// [CHOSEN, not recovered] M13 compiled pass plan (BF2_DX_PASSPLAN=1, off by default). Included inside `class Effect` (Effect.cpp), before apply().
//
// The old pass walk (applyOld -> Runtime::applyPass -> Applier -> applyState/applyShader/applySampler/applyConstants) interprets the pass every time:
// it copies values, converts state words, looks up shaders, parameters and textures by string or map, builds register images and packs them into
// constant buffer bytes. A plan is made once per (technique, pass) from the same data and holds only what a draw needs:
//   - the render, stage and sampler states as (state, word) pairs, the shader pair as device object pointers;
//   - per sampler: the device stage, the texture parameter handle and the sampler state words;
//   - per shader (Direct3D 11/12 facade): the constant buffer image of the static constants and the runs of words that go from parameter storage
//     straight into the constant buffer bytes (the copy plan of the runtime and the layout of packConstantBuffer composed into one list), and the
//     parameters whose newest write decides whether the bytes are current (Runtime::constantsStamp, the same stamp).
// A pass the plan cannot hold (an expression, a selector shader, a shape it does not know) stays on the old path: `unusable`, with the reason logged
// once per technique under BF2_DX_PLANCHECK=1. Nothing is looked up by string, handle map or name while a plan runs, nothing is allocated, no lock is
// taken. Everything is read-only description data except the texture values and parameter words, which are read live.
//
// BF2_DX_PLANCHECK=1 (implies the plan): every apply runs the old walk and the plan with the device setters switched to `capture` (Capture), compares
// the two event lists (state, texture, shader and constant bytes call for call) and logs each difference with effect, technique and pass.
//
// Rules of the D3DX facade kept: an unset texture parameter leaves the stage alone (578086164), CommitChanges only re-sends constants and
// textures (a pass without expressions has no other dynamic state), the shared parameters come in through pullShared() before the plan runs.

    struct PlanSampler {
        DWORD index = 0;                    // device sampler (257 + slot for the vertex stage)
        bool hasTexture = false;            // the sampler value names a texture state
        bool hasHandle = false;
        bf2fx::Handle texture;              // the texture parameter
        std::vector<std::pair<DWORD, DWORD>> states;   // (D3DSAMP_*, word), without the texture
    };
    struct PlanOp {
        enum Kind : std::uint8_t { Render, Stage, SamplerState, Shader, Sampler, Generic, Dynamic } kind = Render;
        std::uint32_t a = 0, b = 0;         // Render: state; Stage/SamplerState: index, state; Shader: stage; Generic: id, index; Dynamic: id, index (a state with an expression: evaluated every time, as in the old walk)
        DWORD word = 0;
        IUnknown* object = nullptr;         // Shader
        const bf2fx::Value* value = nullptr;   // Generic, Dynamic
        std::vector<std::uint32_t> inputs;  // Dynamic: the parameters of the expression; while none of them is written its result stays
        bool lasting = false;               // Dynamic: `inputs` names all of them
        std::uint64_t stamp = 0;            // Dynamic: the newest write to one of them when `computed` was made
        bf2fx::Value computed;
        std::uint32_t sampler = 0;          // Sampler: index into PassPlan::samplers
    };
    struct DirectRun { std::uint32_t parameter, source, byteOffset, words, srcType, dstKind; };   // raw copy when srcType and dstKind are both Float, else per word through the same conversion as the register image
    struct PlanShader {
        const bf2fx::Shader* shader = nullptr;
        bool vertex = false;
        bool direct = false;                // constants: bytes straight from parameter storage (Direct3D 11/12 facade)
        bool bare = false;                  // an asm block: it reads the registers of the device, which other states of the pass write
        std::vector<std::uint32_t> params;  // parameters of the non-sampler bindings: the stamp is the newest write to any of them
        std::vector<std::uint8_t> base;     // constant buffer bytes with the static constants, zero elsewhere
        std::vector<DirectRun> runs;        // those of one parameter lie together
        struct Source { std::uint32_t parameter, first, end; };
        std::vector<Source> sources;        // the parameters of `runs`, each with its part of them
        struct Result { std::uint32_t place, byteOffset, dstKind; };
        const bf2fx::Runtime::Preshader* preshader = nullptr;   // its results go into the bytes too
        std::vector<Result> results;
        std::uint64_t stamp = 0;            // the stamp of the bytes last written
        std::uint64_t seenGeneration = 0;   // the effect generation at which the bytes were last known current: equal again = nothing was written (one compare)
        std::thread::id thread;             // the thread that wrote the memory above: another thread (a draw-list context) never trusts it, the bytes are repacked
        const void* object = nullptr;       // device shader they were written to
        IUnknown* deviceObject = nullptr;
        std::vector<std::uint32_t> samplers;   // indices into PassPlan::samplers (shader sampler bindings)
    };
    struct PassPlan {
        int state = 0;                      // 0 not made, 1 usable, 2 unusable
        std::vector<PlanOp> ops;
        std::vector<PlanSampler> samplers;
        std::vector<PlanShader> shaders;
    };
    std::vector<std::vector<PassPlan>>& planStore() {   // [technique][pass] of the instance in use (owner or this context)
        Live& l = live();
        if (!l.plans) l.plans = std::make_shared<std::vector<std::vector<PassPlan>>>();
        return *static_cast<std::vector<std::vector<PassPlan>>*>(l.plans.get());
    }

    static bool planEnabled() { return passPlanEnabled(); }
    // BF2_DX_PLANCHECK=1 compares the plan with the old walk. There all constants are written in one go first, so 2 checks what is written in pieces.
    static int planCheckLevel() { static const int level = [] { const char* v = std::getenv("BF2_DX_PLANCHECK"); return !v ? 0 : v[0] == '2' ? 2 : 1; }(); return level; }
    static bool planChecking() { return planCheckLevel() == 1; }

    // A sampler value as the plan holds it. False: something dynamic or unknown, the old path keeps the pass.
    bool planSampler(const bf2fx::Value& s, std::uint32_t stage, std::uint32_t slot, PlanSampler& out, std::string& why) {
        auto plain = [](const bf2fx::Value& v) {
            if (!v.expression.empty()) return false;
            for (const auto& st : v.states) if (!st.expression.empty()) return false;
            return true;
        };
        if (!plain(s)) { why = "sampler with an expression"; return false; }
        if (s.type.type < bf2fx::Sampler || s.type.type > 14) { why = "non-sampler reference"; return false; }
        if (const auto h = live().runtime.getParameterByName(s.type.name))
            if (!plain(live().runtime.description().parameters[h.parameter].value)) { why = "sampler parameter with an expression"; return false; }
        out.index = stage == bf2fx::VertexShader ? 257 + slot : slot;
        for (std::size_t i = 0; i < s.stateIds.size(); ++i) {
            const auto id = s.stateIds[i];
            if (id == 4) {
                out.hasTexture = true;
                const auto& v = s.states[i];
                bf2fx::Handle h;
                if (!v.reference.empty()) h = live().runtime.getParameterByName(v.reference);
                else if (!v.words.empty() && v.words[0] < live().runtime.description().objects.size()) h = live().runtime.getParameterByName(live().runtime.description().objects[v.words[0]]);
                if (h) {
                    std::shared_ptr<void> probe;
                    if (!live().runtime.getTexture(h, probe)) { why = "texture reference of wrong type"; return false; }
                    out.hasHandle = true; out.texture = h;
                } else {
                    out.hasHandle = false; out.texture = bf2fx::Handle();
                    if (!v.words.empty() && v.words[0] != 0) { why = "unknown texture object"; return false; }
                }
                continue;
            }
            if (id < 5 || id > 17) { why = "unknown sampler state"; return false; }
            if (s.states[i].words.empty()) { why = "sampler state without data"; return false; }
            out.states.emplace_back(DWORD(id - 4), stateWord(s.states[i], id - 4 == 8));
        }
        return true;
    }

#if defined(BF2_FX_FACADE_D3D11)
    // The constant buffer bytes of a shader as a base image plus runs. False: a shape the plan does not compose (the runtime builds those).
    bool planDirect(const bf2fx::Shader& shader, PlanShader& out, std::string& why) {
        static const bool off = std::getenv("BF2_DX_NOCOPYPLAN") != nullptr || std::getenv("BF2_DX_NODIRECTCONST") != nullptr;
        if (off) { why = "direct constants off"; return false; }
        const auto& cp = live().runtime.planCopy(shader);
        out.preshader = shader.preshader.instructions.empty() ? nullptr : &live().runtime.preshaderOf(shader.preshader);
        if (!cp.composed || (out.preshader && !out.preshader->valid)) { why = "no copy plan"; return false; }
        if (shader.uniforms.empty()) { why = "asm block (no uniforms)"; return false; }
        std::uint32_t size = 0;
        for (const auto& u : shader.uniforms) size = std::max(size, u.index + u.count);
        size = (size + 15) & ~15u;
        if (!size) { why = "empty constant buffer"; return false; }
        std::size_t words = cp.image.size();
        if (out.preshader && !out.preshader->written.empty()) words = std::max(words, (std::size_t(out.preshader->written.back()) + 4) & ~std::size_t(3));
        std::vector<std::int64_t> wordByte(words, -1);
        std::vector<std::uint32_t> wordKind(words, 0);
        for (const auto& u : shader.uniforms) {
            for (std::uint32_t at = 0; at + 4 <= u.count; at += 4) {
                const std::size_t w = std::size_t(u.constant) * 4 + at / 4;
                if (w >= words) break;
                if (wordByte[w] >= 0) { why = "two uniforms on one register word"; return false; }
                wordByte[w] = std::int64_t(u.index + at);
                wordKind[w] = u.kind;
            }
        }
        std::vector<float> image = cp.image;
        image.resize(words, 0.0f);
        std::vector<std::uint8_t> isStatic(words, 0);     // or a result of the preshader, which comes after the parameters too
        for (const auto& s : cp.statics) { if (s.first >= words) { why = "static outside the image"; return false; } image[s.first] = s.second; isStatic[s.first] = 1; }
        out.base.assign(size, 0);
        for (std::size_t w = 0; w < words; ++w) {
            if (wordByte[w] < 0) continue;
            std::uint32_t bits;
            if (wordKind[w] == bf2fx::Float) std::memcpy(&bits, &image[w], 4);
            else if (wordKind[w] == bf2fx::Bool) bits = image[w] != 0.0f;
            else bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(image[w]));
            std::memcpy(out.base.data() + wordByte[w], &bits, 4);
        }
        out.results.clear();
        if (out.preshader)
            for (const std::uint32_t w : out.preshader->written) {
                if (isStatic[w]) continue;                // the static constant wins
                isStatic[w] = 1;
                if (wordByte[w] >= 0) out.results.push_back({ out.preshader->results + w, std::uint32_t(wordByte[w]), wordKind[w] });
            }
        out.runs.clear();
        for (const auto& r : cp.runs) {
            if (r.set != 2) continue;   // integer and bool registers are not in the constant buffer of this facade
            for (std::uint32_t k = 0; k < r.count; ++k) {
                const std::size_t w = std::size_t(r.target) + k;
                if (w >= words) { why = "run outside the image"; return false; }
                if (wordByte[w] < 0 || isStatic[w]) continue;   // not in the buffer, or the static constant wins (statics are applied after the runs)
                if (r.source + k >= live().runtime.parameterWordCount(r.parameter)) { why = "run outside the parameter"; return false; }
                const std::uint32_t byte = std::uint32_t(wordByte[w]);
                if (!out.runs.empty()) {
                    DirectRun& last = out.runs.back();
                    if (last.parameter == r.parameter && last.srcType == r.type && last.dstKind == wordKind[w] && last.source + last.words == r.source + k && last.byteOffset + last.words * 4 == byte) { ++last.words; continue; }
                }
                out.runs.push_back({ r.parameter, r.source + k, byte, 1, r.type, wordKind[w] });
            }
        }
        return true;
    }
#endif

    // Makes the plan of the current technique pass. Returns false (and the reason) when the old path has to keep it.
    bool planBuild(PassPlan& plan, std::string& why) {
        const auto& desc = live().runtime.description();
        const auto& pass = desc.techniques[std::size_t(live().current)].passes[std::size_t(live().active)];
        plan.ops.clear(); plan.samplers.clear(); plan.shaders.clear();
        std::vector<const bf2fx::Shader*> order;
        for (const auto& st : pass.states) {
            const bf2fx::Value& v = st.value;
            PlanOp op;
            const bool dynamicValue = !v.expression.empty();
            if (dynamicValue && (st.id == 146 || st.id == 147)) { why = "shader assignment with an expression"; return false; }
            if (st.id == 146 || st.id == 147) {
                const std::uint32_t stage = st.id == 146 ? bf2fx::VertexShader : bf2fx::PixelShader;
                const bf2fx::Shader* shader = nullptr;
                if (v.type.cls == 4 && !v.words.empty()) {
                    bool dynamic = false;
                    shader = live().runtime.planShader(v.words[0], dynamic);
                    if (dynamic) { why = "selector shader"; return false; }
                } else if (v.words.empty() || v.words[0] != 0) { why = "invalid shader assignment"; return false; }
                op.kind = PlanOp::Shader; op.a = stage;
                if (shader) {
                    const auto it = shaders.find(shader->object);
                    if (it == shaders.end() || !it->second) { why = "shader object not created"; return false; }
                    op.object = it->second;
                    PlanShader ps;
                    ps.shader = shader; ps.vertex = shader->stage == bf2fx::VertexShader; ps.deviceObject = it->second;
                    const auto& handles = live().runtime.planHandles(*shader);
                    for (std::size_t bi = 0; bi < shader->bindings.size(); ++bi) {
                        const auto& b = shader->bindings[bi];
                        if (b.set == 3) {
                            if (!handles[bi]) { why = "unknown sampler binding"; return false; }
                            PlanSampler s;
                            if (!planSampler(*live().runtime.planValue(handles[bi]), shader->stage, b.index, s, why)) return false;
                            ps.samplers.push_back(std::uint32_t(plan.samplers.size()));
                            plan.samplers.push_back(std::move(s));
                        } else if (handles[bi]) {
                            if (std::find(ps.params.begin(), ps.params.end(), handles[bi].parameter) == ps.params.end()) ps.params.push_back(handles[bi].parameter);
                        }
                    }
#if defined(BF2_FX_FACADE_D3D11)
                    std::string direct;
                    ps.direct = planDirect(*shader, ps, direct);
                    if (ps.direct) {
                        std::stable_sort(ps.runs.begin(), ps.runs.end(), [](const DirectRun& a, const DirectRun& b) { return a.parameter < b.parameter; });
                        for (std::uint32_t i = 0; i < ps.runs.size(); ++i) {
                            if (ps.sources.empty() || ps.sources.back().parameter != ps.runs[i].parameter) ps.sources.push_back({ ps.runs[i].parameter, i, i });
                            ps.sources.back().end = i + 1;
                        }
                    }
                    ps.bare = !bf2gfx11::constantBufferSize(*shader);
                    if (!ps.direct) {
                        ps.base.clear(); ps.runs.clear(); ps.results.clear(); ps.preshader = nullptr;
                        if (planChecking()) {
                            static std::set<std::string> seen;
                            const std::string line = desc.techniques[std::size_t(live().current)].name + (ps.vertex ? " vertex: " : " pixel: ") +
                                                     (shader->preshader.instructions.empty() ? direct : "preshader, " + direct);
                            if (seen.insert(line).second) std::fprintf(stderr, "[PLAN] constants made by the runtime: %s\n", line.c_str());
                        }
                    }
#endif
                    plan.shaders.push_back(std::move(ps));
                }
                plan.ops.push_back(op);
                continue;
            }
            if (st.id == 178) {
                PlanSampler s;
                // `Sampler[0] = (DiffuseMapSampler);`, as the effects of the leaves, the soldiers, the ground and the water write it: an expression that
                // only names a sampler, whose states never change. The old path worked it out again for each draw.
                if (dynamicValue && v.expressionType != 1) { why = "sampler state with an expression"; return false; }
                if (!planSampler(dynamicValue ? live().runtime.evaluate(v) : v, bf2fx::PixelShader, st.index, s, why)) return false;
                op.kind = PlanOp::Sampler; op.sampler = std::uint32_t(plan.samplers.size());
                plan.samplers.push_back(std::move(s));
                plan.ops.push_back(op);
                continue;
            }
            if (dynamicValue) {
                if (!(st.id < 121 || (st.id >= 148 && st.id <= 177))) { why = "state id " + std::to_string(st.id); return false; }
                op.kind = PlanOp::Dynamic; op.a = st.id; op.b = st.index; op.value = &v;
                op.lasting = live().runtime.inputsOf(v, op.inputs);
                plan.ops.push_back(op);
                continue;
            }
            if (st.id < 103) {
                if (v.words.empty()) { why = "render state without data"; return false; }
                const unsigned s = kRenderStates[st.id];
                op.kind = PlanOp::Render; op.a = s; op.word = stateWord(v, floatRenderState(s), s == 34 || s == 60);
            } else if (st.id < 121) {
                if (v.words.empty()) { why = "stage state without data"; return false; }
                const unsigned s = kStageStates[st.id - 103];
                op.kind = PlanOp::Stage; op.a = st.index; op.b = s; op.word = stateWord(v, floatStageState(s));
            } else if (st.id >= 165 && st.id <= 177) {
                if (v.words.empty()) { why = "sampler state without data"; return false; }
                const unsigned s = st.id - 164;
                op.kind = PlanOp::SamplerState; op.a = st.index; op.b = s; op.word = stateWord(v, s == 8);
            } else if ((st.id >= 148 && st.id <= 164)) {
                op.kind = PlanOp::Generic; op.a = st.id; op.b = st.index; op.value = &v;
            } else { why = "state id " + std::to_string(st.id); return false; }
            plan.ops.push_back(op);
        }
        return true;
    }

    PassPlan* planFor() {
        if (live().current < 0 || live().active < 0) return nullptr;
        auto& plans = planStore();
        if (plans.empty()) plans.resize(live().runtime.description().techniques.size());
        auto& passes = plans[std::size_t(live().current)];
        if (passes.empty()) passes.resize(live().runtime.description().techniques[std::size_t(live().current)].passes.size());
        PassPlan& plan = passes[std::size_t(live().active)];
        if (plan.state == 0) {
            std::string why;
            plan.state = planBuild(plan, why) ? 1 : 2;
            if (planChecking()) {
                static std::set<std::string> seen;
                static unsigned usable = 0, unusable = 0;
                (plan.state == 1 ? usable : unusable)++;
                const std::string& name = live().runtime.description().techniques[std::size_t(live().current)].name;
                if (plan.state == 2 && seen.insert(name + "/" + why).second)
                    std::fprintf(stderr, "[PLAN] unusable: technique %s pass %d: %s (usable %u, unusable %u so far)\n", name.c_str(), live().active, why.c_str(), usable, unusable);
                else if (plan.state == 1 && ((usable + unusable) % 200) == 0)
                    std::fprintf(stderr, "[PLAN] usable %u, unusable %u\n", usable, unusable);
            }
        }
        return plan.state == 1 ? &plan : nullptr;
    }

    void planSamplerRun(const PlanSampler& p, bool commit) {
        static const bool keepNull = std::getenv("BF2_DX_OLDNULLTEX") == nullptr;
        const std::shared_ptr<void>* const held = p.hasHandle ? live().runtime.heldTexture(p.texture) : nullptr;
        void* const tex = held ? held->get() : nullptr;
        if (p.hasTexture && !(keepNull && !tex)) texture(p.index, static_cast<IDirect3DBaseTexture9*>(tex));
        if (!commit) for (const auto& s : p.states) samplerState(p.index, s.first, s.second);
    }

#if defined(BF2_FX_FACADE_D3D11)
    // BF2_DX_FRAMEMEM: a held block that lives in the job arena must still be readable (a shader packed long ago is packed again).
    bool frameBlockUsable(const PlanShader& ps, bool contextSlot) {
        if (contextSlot) return true;
        bf2d9::Device* const fm = bf2d9::frameMemDevice(dev());
        if (!fm) return true;
        const bf2d9::FrameBlock& b = ps.vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->frameBlock
                                               : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->frameBlock;
        return fm->frameBlockFresh(b);
    }
#endif

    void planShaderRun(PlanShader& ps, PassPlan& plan, bool commit) {
        (void)commit;
        bool done = false;
#if defined(BF2_FX_FACADE_D3D11)
        if (ps.bare) done = true;
        else if (ps.direct) {
            const bf2fx::Runtime& runtime = live().runtime;
            const std::uint64_t generation = live().generation;
            const auto newestInput = [&] { std::uint64_t at = 1; if (ps.preshader) for (const std::uint32_t p : ps.preshader->parameters) at = std::max(at, runtime.parameterVersion(p)); return at; };
            const auto newest = [&] { std::uint64_t at = newestInput(); for (const auto& from : ps.sources) at = std::max(at, runtime.parameterVersion(from.parameter)); return at; };
            std::uint64_t stamp = 0, since = 0;      // since: the bytes are there as of that write, only what was written later goes in
            bf2d9::ContextConstants* const slot = bf2d9::contextConstants(bf2d9::shaderKey(ps.deviceObject, ps.vertex));   // Q1: a recording context packs into its own block
            std::vector<std::uint8_t>& bytes = slot ? slot->bytes : (ps.vertex
                ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->constants
                : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->constants);
            bool& held = slot ? slot->held : (ps.vertex
                ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->effectConstants
                : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->effectConstants);
            // [CHOSEN, not recovered] BF2_DX_FRAMEMEM: the block goes into the job arena; the device shader then carries a FrameBlock and the vector is not the source.
            bf2d9::Device* const fm = (slot || ps.base.empty()) ? nullptr : bf2d9::frameMemDevice(dev());
            bf2d9::FrameBlock& frameBlock = ps.vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->frameBlock
                                                      : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->frameBlock;
            bool upToDate = false;
            if (!forceConstants && ps.thread == std::this_thread::get_id() && ps.object == static_cast<const void*>(ps.deviceObject) && held && (fm ? fm->frameBlockFresh(frameBlock) : !frameBlock.size)) {
                if (ps.seenGeneration == generation) { upToDate = true; ++bf2d9::perfStats().effectPlanFast; }   // no setter ran since: one compare
                else {
                    stamp = newest();
                    since = ps.stamp;
                    if (ps.stamp == stamp) { upToDate = true; ps.seenGeneration = generation; ++bf2d9::perfStats().effectPackSkips; }
                }
            }
            if (!upToDate) {
                if (!stamp) stamp = newest();
                std::uint8_t* image;
                if (fm) {
                    image = fm->frameAlloc(static_cast<std::uint32_t>(ps.base.size()));
                    std::memcpy(image, ps.base.data(), ps.base.size());
                    frameBlock = bf2d9::FrameBlock{ image, static_cast<std::uint32_t>(ps.base.size()), fm->frameEpoch() };
                } else {
                    if (slot || frameBlock.size || bytes.size() != ps.base.size()) since = 0;
                    if (!since) bytes = ps.base;
                    image = bytes.data();
                    if (!slot) {
                        frameBlock = bf2d9::FrameBlock();
                        (ps.vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->constantsWritten
                                   : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->constantsWritten) = bf2d9::nextSerial();
                    }
                }
                if (fm) since = 0;
                const auto write = [&](std::uint8_t* out, std::uint64_t after) {
                    for (const auto& from : ps.sources) {
                        if (after && runtime.parameterVersion(from.parameter) <= after) continue;
                        const std::uint32_t* const parameter = runtime.parameterWords(from.parameter);
                        for (std::uint32_t at = from.first; at < from.end; ++at) {
                            const DirectRun& r = ps.runs[at];
                            const std::uint32_t* words = parameter + r.source;
                            std::uint8_t* to = out + r.byteOffset;
                            if (r.srcType == bf2fx::Float && r.dstKind == bf2fx::Float) {
                                switch (r.words) {   // a known size is copied in place, without a call: one word for a turned matrix, four for a row
                                case 1: std::memcpy(to, words, 4); break;
                                case 3: std::memcpy(to, words, 12); break;
                                case 4: std::memcpy(to, words, 16); break;
                                default: std::memcpy(to, words, std::size_t(r.words) * 4); break;
                                }
                                continue;
                            }
                            for (std::uint32_t k = 0; k < r.words; ++k) {   // the conversion of the register image and of packConstantBuffer, word for word
                                const float f = float(number(words[k], r.srcType));
                                std::uint32_t bits;
                                if (r.dstKind == bf2fx::Float) std::memcpy(&bits, &f, 4);
                                else if (r.dstKind == bf2fx::Bool) bits = f != 0.0f;
                                else bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(f));
                                std::memcpy(to + k * 4, &bits, 4);
                            }
                        }
                    }
                    if (!ps.results.empty() && (!after || newestInput() > after)) {
                        static thread_local std::vector<double> row;
                        runtime.run(*ps.preshader, row);
                        for (const auto& r : ps.results) {
                            const float f = float(row[r.place]);
                            std::uint32_t bits;
                            if (r.dstKind == bf2fx::Float) std::memcpy(&bits, &f, 4);
                            else if (r.dstKind == bf2fx::Bool) bits = f != 0.0f;
                            else bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(f));
                            std::memcpy(out + r.byteOffset, &bits, 4);
                        }
                    }
                };
                write(image, since);
                if (since && planCheckLevel() == 2) {   // the pieces have to make the same bytes as all of it
                    static unsigned pieces = 0, wrong = 0;
                    std::vector<std::uint8_t> whole = ps.base;
                    write(whole.data(), 0);
                    if (whole != bytes && ++wrong <= 20)
                        std::fprintf(stderr, "[PLAN] DIFFERENCE in the constants written in pieces: technique %s\n", runtime.description().techniques[std::size_t(live().current)].name.c_str());
                    if (++pieces % 50000 == 0) std::fprintf(stderr, "[PLAN] %u constant blocks written in pieces, %u wrong\n", pieces, wrong);
                }
                held = true;
                if (slot) { slot->stamp = stamp; slot->stampObject = static_cast<const void*>(ps.deviceObject); }
                ps.thread = std::this_thread::get_id(); ps.stamp = stamp; ps.seenGeneration = generation; ps.object = static_cast<const void*>(ps.deviceObject);
                ++bf2d9::perfStats().effectPlanPacks;
            }
            if (capture) capture->add(9, ps.shader->object, fm ? Capture::hash(frameBlock.data, frameBlock.size) : Capture::hash(bytes.data(), bytes.size()), 0);
            done = true;
        }
#endif
        if (!done) {
#if defined(BF2_FX_FACADE_D3D11)
            // The runtime path for this shader (preshader, an asm block, a shape the direct list does not hold). When no setter ran since the
            // constants were last made and the device shader still holds them, nothing is left to do.
            const bool vertex = ps.vertex;
            const bf2d9::ContextConstants* const heldSlot = bf2d9::contextConstants(bf2d9::shaderKey(ps.deviceObject, ps.vertex));
            const bool held = heldSlot ? heldSlot->held : (vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->effectConstants
                                     : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->effectConstants);
            if (!forceConstants && held && frameBlockUsable(ps, heldSlot != nullptr) && ps.thread == std::this_thread::get_id() && ps.object == static_cast<const void*>(ps.deviceObject) && ps.seenGeneration == live().generation) {
                ++bf2d9::perfStats().effectPlanFast;
            } else
#endif
            {
                const std::uint64_t stamp = live().runtime.constantsStamp(*ps.shader);
                if (!constantsCurrent(*ps.shader, stamp)) {
                    static thread_local bf2fx::Registers scratch;
                    live().runtime.mapConstantsInto(*ps.shader, scratch);
                    applyConstants(*ps.shader, scratch);
                }
#if defined(BF2_FX_FACADE_D3D11)
                ps.thread = std::this_thread::get_id(); ps.seenGeneration = live().generation; ps.object = static_cast<const void*>(ps.deviceObject);
#endif
            }
        }
        for (const std::uint32_t i : ps.samplers) planSamplerRun(plan.samplers[i], commit);
    }

    // Runs a plan: the same device calls, in the same order, as the old walk.
    void planRun(PassPlan& plan, bool commit) {
        std::size_t shaderIndex = 0;
        const bf2fx::Runtime& runtime = live().runtime;
        for (PlanOp& op : plan.ops) {
            switch (op.kind) {
            case PlanOp::Render:       if (!commit) renderState(op.a, op.word); break;
            case PlanOp::Stage:        if (!commit) stageState(op.a, op.b, op.word); break;
            case PlanOp::SamplerState: if (!commit) samplerState(op.a, op.b, op.word); break;
            case PlanOp::Generic:      if (!commit) applyState(op.a, op.b, *op.value); break;
            case PlanOp::Dynamic: {   // a state with an expression: the old walk evaluates it every time (commit too)
                std::uint64_t stamp = 1;
                for (const std::uint32_t p : op.inputs) stamp = std::max(stamp, runtime.parameterVersion(p));
                if (!op.lasting || op.stamp != stamp) {
                    op.stamp = 0;           // should the evaluation be refused
                    op.computed = runtime.evaluate(*op.value);
                    if (op.a < 103) { const unsigned s = kRenderStates[op.a]; op.word = stateWord(op.computed, floatRenderState(s), s == 34 || s == 60); }
                    op.stamp = stamp;
                }
                if (op.a < 103) renderState(kRenderStates[op.a], op.word);
                else applyState(op.a, op.b, op.computed);
#if defined(BF2_FX_FACADE_D3D11)
                ++bf2d9::perfStats().effectPlanDynamic;
#endif
                break;
            }
            case PlanOp::Shader:
                if (!commit) {
                        bindShader(op.a, op.object);
                }
                break;
            case PlanOp::Sampler:      planSamplerRun(plan.samplers[op.sampler], commit); break;
            }
        }
        for (PlanShader& ps : plan.shaders) planShaderRun(ps, plan, commit);
        (void)shaderIndex;
    }

    HRESULT planCheck(PassPlan& plan, bool commit) {
        Capture oldWalk, planned;
        forceConstants = true;
        capture = &oldWalk;
        const HRESULT r1 = applyOld(commit);
        capture = &planned;
        planRun(plan, commit);
        capture = nullptr;
        forceConstants = false;
        static unsigned compares = 0, differences = 0;
        ++compares;
        bool same = r1 == D3D_OK && oldWalk.events.size() == planned.events.size();
        std::size_t at = 0;
        if (same) for (; at < oldWalk.events.size(); ++at) if (oldWalk.events[at] != planned.events[at]) { same = false; break; }
        if (!same) {
            ++differences;
            if (differences <= 40) {
                std::fprintf(stderr, "[PLAN] DIFFERENCE %u in technique %s pass %d (%s): old %zu events, plan %zu events, first difference at %zu, old result 0x%08lX\n",
                             differences, live().runtime.description().techniques[std::size_t(live().current)].name.c_str(), live().active, commit ? "commit" : "begin",
                             oldWalk.events.size(), planned.events.size(), at, static_cast<unsigned long>(r1));
                for (std::size_t k = at; k < at + 2; ++k) {
                    if (k < oldWalk.events.size()) std::fprintf(stderr, "    old  [%zu] kind %llu %llu %llu %llu\n", k, (unsigned long long)oldWalk.events[k][0], (unsigned long long)oldWalk.events[k][1], (unsigned long long)oldWalk.events[k][2], (unsigned long long)oldWalk.events[k][3]);
                    if (k < planned.events.size()) std::fprintf(stderr, "    plan [%zu] kind %llu %llu %llu %llu\n", k, (unsigned long long)planned.events[k][0], (unsigned long long)planned.events[k][1], (unsigned long long)planned.events[k][2], (unsigned long long)planned.events[k][3]);
                }
            }
        }
        if (compares % 5000 == 0) std::fprintf(stderr, "[PLAN] %u compares, %u differences\n", compares, differences);
        return r1;
    }

    HRESULT apply(bool commit) {
        if (!planEnabled() || recording || broken || live().current < 0 || live().active < 0) return applyOld(commit);
        ensureShaders();   // a deferred native build must be finished before a plan can name its device shaders
        PassPlan* plan = planFor();
        if (!plan) {
#if defined(BF2_FX_FACADE_D3D11)
            ++bf2d9::perfStats().effectOldApplies;
#endif
            return applyOld(commit); }
        pullShared();
        if (planChecking()) planCheck(*plan, commit);   // old walk and plan on the capture, nothing reaches the device
        try { planRun(*plan, commit); } catch (const bf2fx::Refused&) { return D3DERR_INVALIDCALL; }   // the old walk answers a refused value the same way
#if defined(BF2_FX_FACADE_D3D11)
        ++bf2d9::perfStats().effectPlanApplies;
#endif
        live().applied = live().generation;
        return D3D_OK;
    }

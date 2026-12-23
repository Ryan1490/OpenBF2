// [CHOSEN, not recovered] See RaDirect.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/ThunkAbi.h"
#include "RaDirect.h"
#include "RaShader.h"

#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginAbi.h"
#include "../Texture.h"

#if defined(BF2_GFX_DX11)
#include "../../Platform/Gfx11/DirectPass.h"

#include <algorithm>
#include <emmintrin.h>
#include <memory>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#endif

namespace dice {
namespace hfe {
namespace dx9rend {

#if defined(BF2_GFX_DX11)
extern void* g_raShaderConstants;                               // RenderQueues.cpp
void stateManagerSetTexture(unsigned int stage, IDirect3DBaseTexture9* texture);        // StateManager.cpp, these three
IDirect3DBaseTexture9* stateManagerWantedTexture(unsigned int stage);
unsigned int stateManagerWantedRenderState(unsigned int state);
#endif

namespace Ra {

#if defined(BF2_GFX_DX11)

namespace {

using bf2gfx11::DirectPass;

// The five blocks a set of parameters reads, by the index of its vectors (RaShader::applyParameterSet).
const int kBlocks = 5;

void blocksOf(RenderQueueEntry* entry, unsigned char* (&blocks)[kBlocks])
{
    blocks[0] = static_cast<unsigned char*>(entry->materialParameters);
    blocks[1] = static_cast<unsigned char*>(entry->objectParameters);
    blocks[2] = static_cast<unsigned char*>(g_raShaderConstants);
    blocks[3] = reinterpret_cast<unsigned char*>(&entry->lighting);
    blocks[4] = reinterpret_cast<unsigned char*>(&entry->lightArray);
}

// One copy from a holder into the constants of a shader, or one texture.
struct Step
{
    enum From { Inside, Behind, Splat, List, Packed, Pointers, Raw, Engine };       // where the value is, seen from the holder
    enum Shape { Straight, Turned };        // Turned: the columns of a matrix, a register each

    unsigned char from, shape, shader, block;
    unsigned int  holder;       // byte of the value in the block, behind the binder table
    unsigned int  to;           // byte in the constants, or the texture stage
    unsigned int  first;        // number of the value
    unsigned int  count;        // numbers, or registers of a turned matrix
    unsigned int  times;        // elements of an array: the same again, toStep and firstStep further
    unsigned int  toStep, firstStep;
    unsigned int  limit;        // List, Pointers: the elements the parameter has, the effect refuses more. Packed: the numbers it has, the effect refuses less.
};

// A parameter that stays with the effect.
struct Kept
{
    unsigned char block;
    unsigned int  holder;       // byte of the holder in the block
    void*         handle;
};

struct State
{
    unsigned char block;
    bool          byte;         // the holder of a bool, else that of an int
    bool          truth;        // the parameter is a bool: any other number is 1
    unsigned int  holder;       // byte of the value
    unsigned int  state;        // D3DRS_*
    unsigned int  word;         // as of the last apply
};

struct Lists
{
    std::vector<Step>  steps;
    std::vector<State> states;
    std::vector<Kept>  kept;
};

const bool g_check = ::getenv("BF2_DX_DIRECTCHECK") != 0;
const bool g_log = ::getenv("BF2_DX_DIRECTLOG") != 0;

} // anonymous namespace

struct RaDirect
{
    DirectPass*       pass;
    int               serial;           // RaShader::m_buildSerial of the parameter vectors
    bool              made;
    Lists             lists[2];         // template, instance
    RenderQueueEntry* templateEntry;    // BF2_DX_DIRECTCHECK: whose template parameters stand
    RaDirect() : pass(0), serial(-1), made(false), templateEntry(0) {}
};

namespace {

// ---- the lists of a pass, made at its first draw ---------------------------------------------------------

struct Asked
{
    const RaBoundParameter* parameter;
    int                     block;
    unsigned int            holder;     // byte of the holder in the block
    RaHolderKind            kind;
    DirectPass::Way         way;
    std::vector<Step>       steps;
    std::vector<unsigned long> places;
};

bool isMatrix(const D3DXPARAMETER_DESC& d) { return d.Class == D3DXPC_MATRIX_ROWS || d.Class == D3DXPC_MATRIX_COLUMNS; }

// The number of the value of a holder that becomes number `packed` of the parameter, as the setter of its kind stores it. False: it brings no such number.
bool sourceOf(RaHolderKind kind, const D3DXPARAMETER_DESC& d, unsigned int packed, unsigned int& source)
{
    const unsigned int per = d.Rows * d.Columns;
    const bool row = d.Class == D3DXPC_SCALAR || d.Class == D3DXPC_VECTOR;
    switch (kind)
    {
    case RaHolderIsVec4:
    case RaHolderIsFloatSplat: source = packed; return row && !d.Elements && packed < 4u;
    case RaHolderIsFloat:      source = packed; return row && !d.Elements && packed < 1u;
    case RaHolderIsVec3:       source = packed; return row && !d.Elements && packed < 3u;
    case RaHolderIsVec2:       source = packed; return row && !d.Elements && packed < 2u;
    case RaHolderIsMat4:
    case RaHolderIsMat4Array:
    case RaHolderIsMatrixPointers:
        if (!isMatrix(d) || !per)
            return false;
        source = packed / per * 16u + packed % per / d.Columns * 4u + packed % per % d.Columns;
        return kind != RaHolderIsMat4 || packed < per;
    case RaHolderIsVec4Array:
        if (d.Class != D3DXPC_VECTOR || !d.Elements)
            return false;
        source = packed / d.Columns * 4u + packed % d.Columns;
        return true;
    case RaHolderIsBytes:        source = packed; return true;
    case RaHolderIsLightPointer: source = packed; return d.Bytes <= 68u;        // what the holder gives; the effect refuses it for two lights
    default: return false;
    }
}

struct Pair { unsigned char shader; unsigned int to, source; };

bool pairBefore(const Pair& a, const Pair& b) { return a.shader != b.shader ? a.shader < b.shader : a.to < b.to; }

// Turns the places of the numbers into as few copies as possible.
void makeSteps(Asked& a, const std::vector<Pair>& pairs)
{
    Step one;
    ::memset(&one, 0, sizeof one);
    one.block  = static_cast<unsigned char>(a.block);
    one.holder = a.holder + static_cast<unsigned int>(sizeof(void*));
    const D3DXPARAMETER_DESC& d = a.parameter->desc;
    const unsigned int elements = d.Elements ? d.Elements : 1u;
    unsigned int element = ~0u;             // numbers of an element in the holder; the copies of an array never cross one
    switch (a.kind)
    {
    case RaHolderIsFloatSplat:     one.from = Step::Splat; break;
    case RaHolderIsLightPointer:   one.from = Step::Behind; break;
    case RaHolderIsMat4Array:      one.from = Step::List; one.limit = elements; element = 16u; break;
    case RaHolderIsVec4Array:      one.from = Step::List; one.limit = elements; element = 4u; break;
    case RaHolderIsMatrixPointers: one.from = Step::Pointers; one.limit = elements; element = 16u; break;
    case RaHolderIsBytes:          one.from = Step::Packed; one.limit = d.Bytes / 4u; break;
    default:                       one.from = Step::Inside; break;
    }
    const bool matrix = isMatrix(d);
    for (size_t i = 0; i < pairs.size();)
    {
        size_t end = i + 1;
        while (end < pairs.size() && pairs[end].shader == pairs[i].shader && pairs[end].to == pairs[end - 1].to + 4u
               && pairs[end].source / element == pairs[i].source / element)
            ++end;
        Step s = one;
        s.shader = pairs[i].shader;
        s.to     = pairs[i].to;
        s.first  = pairs[i].source;
        s.times  = 1u;
        size_t straight = i + 1;
        while (straight < end && pairs[straight].source == pairs[straight - 1].source + 1u)
            ++straight;
        size_t turned = i;
        if (matrix && a.kind != RaHolderIsBytes && s.first % 16u == 0u)
            while (turned < end && turned - i < 16u && pairs[turned].source == s.first + (turned - i) % 4u * 4u + (turned - i) / 4u)
                ++turned;
        const unsigned int registers = static_cast<unsigned int>(turned - i) / 4u;
        if (registers && 4u * registers > straight - i)
        {
            s.shape = Step::Turned;
            s.count = registers;
            i += 4u * registers;
        }
        else
        {
            s.shape = Step::Straight;
            s.count = static_cast<unsigned int>(straight - i);
            i = straight;
        }
        if (element != ~0u && !a.steps.empty())
        {
            Step& last = a.steps.back();        // the same for the next element of an array
            if (last.shader == s.shader && last.shape == s.shape && last.count == s.count && s.first == last.first + last.times * element
                && (last.times == 1u ? s.to > last.to : s.to == last.to + last.times * last.toStep))
            {
                if (last.times == 1u)
                {
                    last.toStep = s.to - last.to;
                    last.firstStep = element;
                }
                ++last.times;
                continue;
            }
        }
        a.steps.push_back(s);
    }
}

void askFor(Asked& a, DirectPass& pass)
{
    std::vector<DirectPass::Number> numbers;
    a.way = pass.ask(reinterpret_cast<const char*>(a.parameter->handle), numbers, a.places);
    if (a.way == DirectPass::Textures && a.kind != RaHolderIsTexture && a.kind != RaHolderIsEngineTexture)
        a.way = DirectPass::ByEffect;
    if (a.way == DirectPass::States && a.kind != RaHolderIsBool && a.kind != RaHolderIsInt)
        a.way = DirectPass::ByEffect;
    if (a.way == DirectPass::Textures)
        for (size_t i = 0; i < a.places.size(); ++i)
        {
            Step s;
            ::memset(&s, 0, sizeof s);
            s.from   = static_cast<unsigned char>(a.kind == RaHolderIsTexture ? Step::Raw : Step::Engine);
            s.block  = static_cast<unsigned char>(a.block);
            s.holder = a.holder + static_cast<unsigned int>(sizeof(void*));
            s.to     = static_cast<unsigned int>(a.places[i]);
            a.steps.push_back(s);
        }
    if (a.way != DirectPass::Constants)
        return;
    std::vector<Pair> pairs;
    for (size_t i = 0; i < numbers.size(); ++i)
    {
        Pair p;
        p.shader = numbers[i].shader;
        p.to     = numbers[i].to;
        if (!sourceOf(a.kind, a.parameter->desc, numbers[i].from, p.source) || p.to + 4u > pass.block[p.shader].size)
        {
            a.way = DirectPass::ByEffect;
            return;
        }
        pairs.push_back(p);
    }
    std::sort(pairs.begin(), pairs.end(), pairBefore);
    makeSteps(a, pairs);
}

void collect(std::vector<Asked>& out, const std::vector<RaBoundParameter>* set, unsigned char* const* blocks)
{
    static const int kOrder[kBlocks] = { 0, 1, 2, 4, 3 };
    struct BlockHeader { void* vptr; const std::vector<int>* registry; };
    for (int k = 0; k < kBlocks; ++k)
    {
        const int block = kOrder[k];
        if (set[block].empty())
            continue;
        const std::vector<int>& offsets = *reinterpret_cast<const BlockHeader*>(blocks[block])->registry;
        for (size_t i = 0; i < set[block].size(); ++i)
        {
            Asked a;
            a.parameter = &set[block][i];
            a.block  = block;
            a.holder = static_cast<unsigned int>(offsets[a.parameter->offset]);
            const void* const table = *reinterpret_cast<void**>(blocks[block] + a.holder);
            a.kind = block == 2 ? raConstantsHolderKind(table) : raHolderKind(table);
            a.way = DirectPass::ByEffect;
            out.push_back(a);
        }
    }
}

void make(RaDirect& direct, RaShader* shader, RenderQueueEntry* entry)
{
    unsigned char* blocks[kBlocks];
    blocksOf(entry, blocks);
    std::vector<Asked> all[2];
    collect(all[0], shader->m_templateParameters, blocks);
    collect(all[1], shader->m_instanceParameters, blocks);
    for (int set = 0; set < 2; ++set)
        for (size_t i = 0; i < all[set].size(); ++i)
            askFor(all[set][i], *direct.pass);
    // A parameter that is set in two places goes one way.
    for (int set = 0; set < 2; ++set)
        for (size_t i = 0; i < all[set].size(); ++i)
            for (int other = 0; other < 2; ++other)
                for (size_t k = 0; k < all[other].size(); ++k)
                    if (all[other][k].parameter->handle == all[set][i].parameter->handle && all[other][k].way == DirectPass::ByEffect)
                        all[set][i].way = DirectPass::ByEffect;
    unsigned int ways[5] = { 0, 0, 0, 0, 0 };
    std::string left;
    for (int set = 0; set < 2; ++set)
    {
        Lists& lists = direct.lists[set];
        lists = Lists();
        for (size_t i = 0; i < all[set].size(); ++i)
        {
            const Asked& a = all[set][i];
            ++ways[a.way];
            if (a.way == DirectPass::ByEffect)
            {
                Kept kept;
                kept.block  = static_cast<unsigned char>(a.block);
                kept.holder = a.holder;
                kept.handle = a.parameter->handle;
                lists.kept.push_back(kept);
                left += " " + a.parameter->name;
                continue;
            }
            direct.pass->take(reinterpret_cast<const char*>(a.parameter->handle));
            lists.steps.insert(lists.steps.end(), a.steps.begin(), a.steps.end());
            for (size_t k = 0; a.way == DirectPass::States && k < a.places.size(); ++k)
            {
                State s;
                s.block  = static_cast<unsigned char>(a.block);
                s.byte   = a.kind == RaHolderIsBool;
                s.truth  = a.parameter->desc.Type == D3DXPT_BOOL;
                s.holder = a.holder + static_cast<unsigned int>(sizeof(void*));
                s.state  = static_cast<unsigned int>(a.places[k]);
                s.word   = 0;
                lists.states.push_back(s);
            }
        }
    }
    direct.made = true;
    if (g_log || g_check)
        ::renddx9abi::logf("[DIRECT] %s: %u to constants (%u copies), %u textures, %u states, %u unused, %u left to the effect:%s", shader->m_name.c_str(),
                           ways[DirectPass::Constants], static_cast<unsigned int>(direct.lists[0].steps.size() + direct.lists[1].steps.size()), ways[DirectPass::Textures],
                           ways[DirectPass::States], ways[DirectPass::Unused], ways[DirectPass::ByEffect], left.c_str());
}

// ---- a draw --------------------------------------------------------------------------------------------------

// Copies and tells whether anything was different.
inline unsigned int put(unsigned char* to, const float* from, unsigned int count)
{
    __m128i differs = _mm_setzero_si128();
    unsigned int i = 0;
    for (; i + 4u <= count; i += 4u)
    {
        const __m128i now = _mm_loadu_si128(reinterpret_cast<const __m128i*>(from + i));
        __m128i* const place = reinterpret_cast<__m128i*>(to + 4u * i);
        differs = _mm_or_si128(differs, _mm_xor_si128(now, _mm_loadu_si128(place)));
        _mm_storeu_si128(place, now);
    }
    unsigned int rest = 0;
    for (; i < count; ++i)
    {
        unsigned int now, before;
        ::memcpy(&now, from + i, 4u);
        ::memcpy(&before, to + 4u * i, 4u);
        rest |= now ^ before;
        ::memcpy(to + 4u * i, &now, 4u);
    }
    return rest | static_cast<unsigned int>(_mm_movemask_epi8(_mm_cmpeq_epi32(differs, _mm_setzero_si128())) ^ 0xFFFF);
}

inline unsigned int putTurned(unsigned char* to, const float* from, unsigned int registers)
{
    __m128 a = _mm_loadu_ps(from), b = _mm_loadu_ps(from + 4), c = _mm_loadu_ps(from + 8), d = _mm_loadu_ps(from + 12);
    _MM_TRANSPOSE4_PS(a, b, c, d);
    float columns[16];
    _mm_storeu_ps(columns, a);
    _mm_storeu_ps(columns + 4, b);
    _mm_storeu_ps(columns + 8, c);
    _mm_storeu_ps(columns + 12, d);
    return put(to, columns, 4u * registers);
}

inline unsigned int putOne(const Step& s, unsigned char* to, const float* from)
{
    return s.shape == Step::Turned ? putTurned(to, from, s.count) : put(to, from, s.count);
}

void run(const std::vector<Step>& steps, unsigned char* const* blocks, const DirectPass& pass)
{
    unsigned int changed[2] = { 0, 0 };
    const Step* s = steps.data();
    for (const Step* const end = s + steps.size(); s != end; ++s)
    {
        const unsigned char* const value = blocks[s->block] + s->holder;
        unsigned char* const to = pass.block[s->shader].bytes + s->to;
        switch (s->from)
        {
        case Step::Inside:
            changed[s->shader] |= putOne(*s, to, reinterpret_cast<const float*>(value) + s->first);
            break;
        case Step::Raw:
            // [CHOSEN, not recovered] As the effect does it here: a texture that is not set leaves the stage alone.
            if (IDirect3DBaseTexture9* const texture = *reinterpret_cast<IDirect3DBaseTexture9* const*>(value))
                stateManagerSetTexture(s->to, texture);
            break;
        case Step::Engine:
            if (const EngineTexture* const texture = *reinterpret_cast<EngineTexture* const*>(value))
                if (texture->baseTexture)
                    stateManagerSetTexture(s->to, texture->baseTexture);
            break;
        case Step::Splat:
        {
            const float f = *reinterpret_cast<const float*>(value);
            const float all[4] = { f, f, f, f };
            changed[s->shader] |= put(to, all, s->count);
            break;
        }
        case Step::Behind:
            if (const float* const from = *reinterpret_cast<const float* const*>(value))
                changed[s->shader] |= putOne(*s, to, from + s->first);
            break;
        case Step::Packed:
        {
            const std::vector<unsigned char>& bytes = *reinterpret_cast<const std::vector<unsigned char>*>(value);
            if (bytes.size() / 4u >= s->limit)
                changed[s->shader] |= putOne(*s, to, reinterpret_cast<const float*>(bytes.data()) + s->first);
            break;
        }
        case Step::List:
        {
            const std::vector<unsigned char>& bytes = *reinterpret_cast<const std::vector<unsigned char>*>(value);
            const unsigned int each = s->firstStep ? s->firstStep : s->shape == Step::Turned ? 16u : 4u;
            const unsigned int numbers = static_cast<unsigned int>(bytes.size() / 4u);
            if (numbers > s->limit * each)
                break;                                          // more elements than the parameter has: the effect refuses all of them
            const float* const from = reinterpret_cast<const float*>(bytes.data());
            for (unsigned int i = 0, first = s->first; i < s->times && first < numbers; ++i, first += s->firstStep)
                changed[s->shader] |= putOne(*s, to + i * s->toStep, from + first);
            break;
        }
        case Step::Pointers:
        {
            const RaParamPair& pair = *reinterpret_cast<const RaParamPair*>(value - offsetof(RaParamPair, a));
            const float* const* const matrices = reinterpret_cast<const float* const*>(pair.a);
            if (!matrices || pair.b > s->limit)
                break;
            for (unsigned int i = 0, element = s->first / 16u; i < s->times && element < pair.b; ++i, ++element)
                if (const float* const from = matrices[element])
                    changed[s->shader] |= putOne(*s, to + i * s->toStep, from + s->first % 16u);
            break;
        }
        }
    }
    if (changed[0]) pass.block[0].changed();
    if (changed[1]) pass.block[1].changed();
}

unsigned long wantedState(unsigned long state) { return stateManagerWantedRenderState(static_cast<unsigned int>(state)); }
IDirect3DBaseTexture9* wantedTexture(unsigned long stage) { return stateManagerWantedTexture(static_cast<unsigned int>(stage)); }

} // anonymous namespace

RaDirect* raDirectOpen(RaShader* shader)
{
    DirectPass* const pass = bf2gfx11::directPass(static_cast<ID3DXEffect*>(shader->m_effect));
    if (!pass)
        return 0;
    RaDirect* direct = static_cast<RaDirect*>(pass->user.get());
    if (!direct || direct->serial != shader->m_buildSerial)
    {
        const std::shared_ptr<RaDirect> made = std::make_shared<RaDirect>();
        made->pass = pass;
        made->serial = shader->m_buildSerial;
        pass->user = made;
        direct = made.get();
    }
    return direct;
}

void raDirectApply(RaDirect* direct, RaShader* shader, RenderQueueEntry* entry, bool instance)
{
    if (!direct->made)
        make(*direct, shader, entry);
    unsigned char* blocks[kBlocks];
    blocksOf(entry, blocks);
    Lists& lists = direct->lists[instance ? 1 : 0];
    run(lists.steps, blocks, *direct->pass);
    for (size_t i = 0; i < lists.states.size(); ++i)
    {
        State& s = lists.states[i];
        const unsigned char* const value = blocks[s.block] + s.holder;
        s.word = s.byte ? *value : *reinterpret_cast<const unsigned int*>(value);
        if (s.truth || s.byte)
            s.word = s.word ? 1u : 0u;
    }
    typedef int (__thiscall* ApplyFn)(void*, void*, void*);
    for (size_t i = 0; i < lists.kept.size(); ++i)
    {
        unsigned char* const holder = blocks[lists.kept[i].block] + lists.kept[i].holder;
        reinterpret_cast<ApplyFn>((*reinterpret_cast<void***>(holder))[0])(holder, shader->m_effect, lists.kept[i].handle);
    }
    if (!instance)
        direct->templateEntry = entry;
}

void raDirectPreDraw(RaDirect* direct, RaShader* shader, RenderQueueEntry* entry)
{
    for (int set = 0; set < 2; ++set)
        for (size_t i = 0; i < direct->lists[set].states.size(); ++i)
            stateManagerSetRenderState(direct->lists[set].states[i].state, direct->lists[set].states[i].word);
    if (!g_check || !direct->made)
    {
        stateManagerPreDrawApply();
        return;
    }
    // The effect gets the parameters too, and says after its commit whether everything stands where it would have put it.
    static unsigned long long checks = 0, wrong = 0;
    if (direct->templateEntry)
        shader->applyParameterSet(shader->m_templateParameters, direct->templateEntry);
    shader->applyParameterSet(shader->m_instanceParameters, entry);
    stateManagerPreDrawApply();
    static const DirectPass::Seen seen = { &wantedTexture, &wantedState };
    std::string what;
    if (!direct->pass->agrees(seen, what) && ++wrong <= 40)
        ::renddx9abi::logf("[DIRECT] DIFFERENCE %llu in %s, %s", wrong, shader->m_name.c_str(), what.c_str());
    if (++checks % 100000 == 0)
        ::renddx9abi::logf("[DIRECT] %llu draws checked, %llu differences", checks, wrong);
}

#else

RaDirect* raDirectOpen(RaShader*) { return 0; }
void raDirectApply(RaDirect*, RaShader*, RenderQueueEntry*, bool) {}
void raDirectPreDraw(RaDirect*, RaShader*, RenderQueueEntry*) { stateManagerPreDrawApply(); }

#endif // BF2_GFX_DX11

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9

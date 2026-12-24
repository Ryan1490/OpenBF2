// [CHOSEN, not recovered] CPU parameter and expression execution; G4 owns the D3DX/Metal facade.
#pragma once
#include "Cache.h"
#include <array>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace bf2fx {
// A parameter, one of its elements, or one member of a struct parameter/element (D3DX9_25
// allows members of a non-array struct or of one element of a struct array), or one element
// of an array member (UserData.uvMatrix[2]).
struct Handle {
    uint32_t parameter = UINT32_MAX, element = UINT32_MAX, member = UINT32_MAX, memberElement = UINT32_MAX;
    explicit operator bool() const { return parameter!=UINT32_MAX; }
};
struct ParameterDesc {
    Type type;
    std::string semantic;
    uint32_t bytes = 0, annotations = 0, flags = 0;
};
struct Registers {
    std::vector<float> f;
    std::vector<int32_t> i;
    std::vector<uint8_t> b;
    // Set components only; G4 overlays these on device registers set by indexed pass states.
    std::vector<uint8_t> knownF,knownI,knownB;
};
class Callbacks {
public:
    virtual ~Callbacks() = default;
    // These IDs are FX2/MojoShader IDs. G4 must map them explicitly to its device states.
    virtual void state(uint32_t id,uint32_t index,const Value& value) = 0;
    virtual void shader(uint32_t stage,const Shader* shader) = 0;
    virtual void constants(const Shader& shader,const Registers& registers) = 0;
    virtual void sampler(uint32_t stage,uint32_t slot,const Value& sampler,
                         const std::shared_ptr<void>& texture) = 0;
    virtual bool validate(const Pass& pass,const Description& effect) = 0;
    // [CHOSEN, not recovered] True when the constants last delivered for `shader` were built from the same parameter values (`stamp` is
    // Runtime::constantsStamp): applyPass then skips mapConstants and constants() for it. Default: always rebuild.
    virtual bool constantsCurrent(const Shader&,uint64_t) { return false; }
};
// [CHOSEN, not recovered] Effect data outside the executable subset (malformed or unsupported
// IR; no shipped effect selects any) is refused: refuse()
// logs once (Unsupported.h) and throws Refused. The public entry points catch it and fail like
// an ordinary caller error (bad handles, sizes or technique indices return false); a refused
// construction leaves valid() false and D3DXCreateEffect fails. evaluate, mapConstants and
// packConstants may throw Refused to direct callers.
struct Refused : std::runtime_error { using std::runtime_error::runtime_error; };
class Runtime {
public:
    explicit Runtime(Description description) : Runtime(std::make_shared<Description>(std::move(description))) {}
    // [CHOSEN, not recovered] The effect that made the description holds it too, so that its shaders are not in memory twice. No setShaders then.
    explicit Runtime(std::shared_ptr<Description> description);
    // [CHOSEN, not recovered] Q1 step 3: a twin shares the description (and its shader records, so the Shader pointers the plans keep stay valid) and starts with a copy of the
    // values, versions, clock and textures of `base`. A drawing context uses a twin so it never writes the values of the owner. Make it after setShaders (the records must not change later).
    Runtime(const Runtime& base, bool twin);
    void copyValuesFrom(const Runtime& base);   // values, versions, clock, textures (the description is the same)
    bool valid() const { return valid_; }
    const Description& description() const { return data_; }
    // Native deferred builds: the shader records arrive after construction (same objects).
    void setShaders(std::vector<Shader> shaders) { data_.shaders = std::move(shaders); }
    Handle getParameterByName(const std::string& name) const;
    Handle getParameterElement(Handle parameter,uint32_t index) const;
    // Struct members: D3DX's GetParameter/GetParameterByName with a struct parent handle.
    Handle getParameterMember(Handle parent,uint32_t index) const;
    Handle getParameterMember(Handle parent,const std::string& name) const;
    bool getParameterDesc(Handle parameter,ParameterDesc& desc) const;
    const Value* getAnnotation(Handle parameter,const std::string& name) const;
    const Value* getAnnotation(Handle parameter,uint32_t index) const;
    int getTechniqueByName(const std::string& name) const;
    int findNextValidTechnique(int previous,Callbacks& callbacks) const;
    bool setFloat(Handle,float); bool getFloat(Handle,float&) const;
    bool setInt(Handle,int32_t); bool getInt(Handle,int32_t&) const;
    bool setBool(Handle,bool); bool getBool(Handle,bool&) const;
    bool setFloatArray(Handle,const float*,size_t); bool getFloatArray(Handle,float*,size_t) const;
    bool setIntArray(Handle,const int32_t*,size_t); bool getIntArray(Handle,int32_t*,size_t) const;
    bool setBoolArray(Handle,const int32_t*,size_t); bool getBoolArray(Handle,int32_t*,size_t) const;
    bool setVector(Handle,const std::array<float,4>&); bool getVector(Handle,std::array<float,4>&) const;
    bool setVectorArray(Handle,const float*,size_t); bool getVectorArray(Handle,float*,size_t) const;
    // Matrices at the API are D3DX row-major 4x4. Parameter dimensions select the used subset.
    bool setMatrix(Handle,const float*,bool transpose=false); bool getMatrix(Handle,float*,bool transpose=false) const;
    bool setMatrixArray(Handle,const float*,size_t,bool transpose=false);
    bool getMatrixArray(Handle,float*,size_t,bool transpose=false) const;
    bool setValue(Handle,const void*,size_t); bool getValue(Handle,void*,size_t) const;
    // Set/GetValue follow D3DX9_25: at least the parameter's packed bytes, exactly those copied;
    // structs use D3DX's packed member layout (a float3 is 12 bytes) and bools store 0/1.
    // The shared owner is supplied by G4; a raw D3D texture pointer is never truncated into FX2 words.
    bool setTexture(Handle,std::shared_ptr<void>); bool getTexture(Handle,std::shared_ptr<void>&) const;
    // skip (optional): one byte per pass state; a non-zero byte means the caller already applied that state (M10 flat pass block).
    bool applyPass(uint32_t technique,uint32_t pass,Callbacks&,const std::vector<uint8_t>* skip=nullptr) const;
    Value evaluate(const Value&) const;
    std::vector<float> evaluate(const Program&,std::vector<float> output={}) const;
    // The newest write (a counter) to any parameter the constants of `shader` are built from: equal stamps = equal constants.
    uint64_t constantsStamp(const Shader&) const;
    Registers mapConstants(const Shader&) const;
    void mapConstantsInto(const Shader&,Registers&) const; // reuses the vectors of `regs` (the draw path keeps one scratch per thread)
    // Packs MojoShader's dense MSL buffer(0) float4/int4/bool arrays, in reflection order.
    Bytes packConstants(const Shader&,const Registers&) const;
    // [CHOSEN, not recovered] M13 pass plan support (Platform/Gfx/Metal/EffectPlan.inc): read-only views for a plan the facade makes once per pass. No behaviour
    // of the runtime changes.
    struct CopyRun { uint32_t parameter, source, target, count, set, type; };   // set: 0 bool, 1 int, 2 float registers; type: parameter word type
    struct CopyPlan {
        bool valid = false;
        bool composed = false;         // valid but for a preshader, whose results are not in here
        std::vector<float> image;
        std::vector<uint8_t> known;
        std::vector<int32_t> imageI;
        std::vector<uint8_t> knownI;
        std::vector<uint8_t> imageB;   // bool registers (Registers::b)
        std::vector<uint8_t> knownB;
        std::vector<CopyRun> runs;
        std::vector<std::pair<uint32_t, float>> statics;   // applied after the runs, as in the generic order
        std::vector<std::pair<uint32_t, int32_t>> staticsI;
        std::vector<std::pair<uint32_t, uint8_t>> staticsB;
    };
    const CopyPlan& planCopy(const Shader& shader) const { return copyPlanOf(shader); }
    // [CHOSEN, not recovered] A preshader made ready once: every operand is a place in one row of numbers (zeros, inputs, literals, temporaries, results),
    // so that a draw runs the instructions without looking anything up. evaluate() stays for what is not valid here (an indexed operand, a result
    // that is read before it is written), and BF2_DX_PLANCHECK=1 compares the two.
    struct Preshader {
        bool valid = false;
        struct Load { uint32_t parameter, source, target, type; };
        struct Step { uint32_t opcode, elements, from[3], to; bool spread, result; };   // spread: one number is the first operand of all lanes; result: a float
        std::vector<Load> loads;
        std::vector<Step> steps;
        std::vector<double> row;               // the literals are in place
        uint32_t results = 0;                  // where they begin in `row`
        std::vector<uint32_t> written;         // the results that are made, by number of the float register component
        std::vector<uint32_t> parameters;      // the inputs
    };
    const Preshader& preshaderOf(const Program&) const;
    void run(const Preshader&,std::vector<double>& row) const;
    // The first result of a program, as evaluate() leaves it in a value of the type `type`.
    uint32_t firstWord(const Preshader&,uint32_t type) const;
    const std::vector<Handle>& planHandles(const Shader& shader) const { return handlesOf(shader); }
    const Value* planValue(Handle h) const { return value(h); }
    // The device shader record of a shader object; `dynamic` is set when the answer depends on parameter values (a selector) or the object is unknown.
    const Shader* planShader(uint32_t object,bool& dynamic) const;
    // The shader a selector stands for now (null for none), and the parameters that decide it. False: something here is unknown to the plan.
    bool chosenShader(uint32_t object,const Shader*& chosen,std::vector<uint32_t>& inputs) const;
    uint64_t parameterVersion(uint32_t parameter) const { return values_[parameter].version; }
    uint64_t clock() const { return clock_; }   // the newest of all versions: the same again, and no parameter has another value than before
    // [CHOSEN, not recovered] For the calls of a draw, without the copies that getParameterDesc and getTexture make: the type code of what a
    // handle stands for (0 for none), and the place that holds a texture parameter (null for another type).
    uint32_t typeOf(Handle h) const { return viewShape(h).type; }
    // How many elements a parameter has, 1 without an array and 0 for anything but a whole parameter.
    uint32_t elementsOf(Handle h) const {
        return h.parameter < values_.size() && h.element == UINT32_MAX && h.member == UINT32_MAX ? std::max(1u, values_[h.parameter].elements) : 0;
    }
    const std::shared_ptr<void>* heldTexture(Handle h) const;
    // The parameters the result of a state with an expression depends on; false when one of them is unknown.
    bool inputsOf(const Value& state,std::vector<uint32_t>& out) const;
    const uint32_t* parameterWords(uint32_t parameter) const { return values_[parameter].words; }
    // Which number of a value, in the order of SetValue, a word of the storage of a whole parameter is; -1 for padding and for what has no such order.
    int64_t packedPlace(uint32_t parameter,uint32_t word) const;
    size_t parameterWordCount(uint32_t parameter) const { return values_[parameter].size(); }
private:
    // [CHOSEN, not recovered] Resolved parameter names (a lookup scanned every parameter and built strings; the
    // draw path asks for each shader binding on every apply). The description never changes after construction.
    mutable std::recursive_mutex cacheMutex_;   // guards the five lazy caches below (filled on first use by any thread)
    mutable std::unordered_map<std::string, Handle> nameCache_;
    // The parameter handle of every binding of a shader, resolved once (applyPass/mapConstants ran a string hash per binding per draw).
    mutable std::unordered_map<const Shader*, std::vector<Handle>> bindingHandles_;
    const std::vector<Handle>& handlesOf(const Shader&) const;
    // [CHOSEN, not recovered] A shader whose constants are parameters copied as they are (no preshader), structs of floats included, gets a
    // plan made once: the register image with its known flags, the static constants, and the runs of words to copy from the parameters.
    // mapConstantsInto then does plain copies. Anything else keeps the generic conversion. BF2_DX_NOCOPYPLAN=1 turns the plans off.
    mutable std::unordered_map<const Shader*, CopyPlan> copyPlans_;
    const CopyPlan& copyPlanOf(const Shader&) const;
    mutable std::unordered_map<const Program*, std::vector<Handle>> programHandles_; // preshader inputs, resolved once
    mutable std::unordered_map<const Program*, Preshader> preshaders_;
    mutable std::unordered_map<uint32_t, size_t> shaderIndex_; // FX2 object -> index in data_.shaders (resolveShader scanned them all per draw)
    Handle resolveParameterName(const std::string& name) const;
    bool valid_ = true;
    std::shared_ptr<Description> dataOwner_;   // shared with the twins
    Description& data_;
    // [CHOSEN, not recovered] What a draw asks of a parameter, side by side for all of them, and their words in one piece of memory. The descriptions
    // are large and scattered: every write and every read of a parameter waited for memory several times.
    struct Slot {
        uint32_t* words = nullptr;             // in store_
        uint64_t version = 1;                  // the value of clock_ at the last write
        std::shared_ptr<void>* held = nullptr; // in textures_, for a texture parameter
        uint32_t count = 0;                    // of words
        uint32_t elements = 0;                 // 0: no array
        uint8_t rows = 0, columns = 0;
        bool plain = false;                    // floats, no struct, at most four to a row: setRows and setFullRows write it
        size_t size() const { return count; }
        uint32_t* data() const { return words; }
        uint32_t& operator[](size_t i) const { return words[i]; }
    };
    std::vector<Slot> values_;
    std::vector<uint32_t> store_;
    std::vector<std::shared_ptr<void>> textures_;
    uint64_t clock_ = 1;
    void placeValues();
    // The slot of all of a parameter or of one element when setRows can write it, else null.
    Slot* plainSlot(Handle h) {
        if (h.member != UINT32_MAX || h.parameter >= values_.size()) return nullptr;
        Slot& s = values_[h.parameter];
        return s.plain && (h.element == UINT32_MAX || h.element < s.elements) ? &s : nullptr;
    }
    const Value* value(Handle) const;
    struct Component { size_t word; uint32_t type; };
    // The components of one element of a struct, in the order of SetValue, by parameter: made at the first write.
    std::unordered_map<uint32_t, std::vector<Component>> structParts_;
    bool setStruct(Handle,const void* data,size_t bytes);
    std::vector<Component> components(Handle) const;
    Type viewType(Handle) const;
    // The numeric shape of viewType(h) without copying the name and the member list (setters call it for every parameter write).
    struct Shape { uint32_t type=0,cls=0,rows=0,columns=0,elements=0; };
    Shape viewShape(Handle) const;
    bool setNumeric(Handle,uint32_t,const void*,size_t);
    template<class Row> bool setRows(Slot&,uint32_t element,size_t rows,uint32_t columns,const Row& rowOf);
    bool setFullRows(Slot&,uint32_t element,size_t rows,const void* data);
    bool getNumeric(Handle,uint32_t,void*,size_t) const;
    const Shader* resolveShader(uint32_t object,uint32_t depth=0) const;
    void applySampler(const Value&,uint32_t stage,uint32_t slot,Callbacks&) const;
};
[[noreturn]] void refuse(const std::string& method,const std::string& detail);
} // namespace bf2fx

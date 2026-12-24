// [CHOSEN, not recovered] Port implementation using the local MojoShader FX2/CTAB contract.
#if defined(__APPLE__) || (defined(__linux__) && defined(BF2_GFX_DXVK)) || defined(BF2_GFX_DX11)
#include "Runtime.h"
#include "../Unsupported.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <set>
#include <stdexcept>

namespace bf2fx {
[[noreturn]] void refuse(const std::string& method,const std::string& detail) {
    // Extend executable IR only with real-effect fixtures and numerical/state-update checks;
    // never default unsupported work to zero (Runtime.h: the operation fails instead).
    bf2gfx::unsupported("bf2fx::"+method+": "+detail);
    throw Refused(method+": "+detail);
}
template<class A,class B> static A bits(B b) { static_assert(sizeof(A)==sizeof(B),"bit width"); A a;std::memcpy(&a,&b,sizeof(a));return a; }
template<class T> static bool numeric(const T& t) {return t.type>=Bool && t.type<=Float && t.cls<=3;}
static bool texture(const Type& t) {return t.type>=Texture && t.type<Sampler;}
template<class T> static uint32_t elements(const T& t) {return std::max(1u,t.elements);}
static double number(uint32_t word,uint32_t type) {return type==Float?double(bits<float>(word)):type==Bool?double(word!=0):double(bits<int32_t>(word));}
static int32_t integer(double v) {
    // [CHOSEN, not recovered] D3DX numeric setters use x86 truncation for nonfinite/out-of-range inputs.
    return !std::isfinite(v) || v<INT32_MIN || v>=2147483648.0 ? INT32_MIN:int32_t(v);
}
static uint32_t word(double v,uint32_t type) {return type==Float?bits<uint32_t>(float(v)):type==Bool?uint32_t(v!=0):bits<uint32_t>(integer(v));}
// [CHOSEN, not recovered] Struct storage: per element, each member in order, each logical member
// row padded to four words (a matrix member is logical row-major, class MATRIX_ROWS, as both
// exporters describe it and as D3DX9_25's member descriptors report it). Struct-in-struct and
// object members stop by name until a real effect needs them.
static bool structType(const Type& t) {return t.cls==5;}
static void checkStruct(const Type& t) {
    for(const auto& m:t.members) {
        if(structType(m))refuse("Runtime::components","Nested struct member: "+t.name+"."+m.name);
        if(!numeric(m))refuse("Runtime::components","Non-numeric struct member: "+t.name+"."+m.name);
        if(m.cls==3 || m.rows<1 || m.rows>4 || m.columns<1 || m.columns>4)
            refuse("Runtime::components","Struct member matrix not in logical-row form: "+t.name+"."+m.name);
    }
}
static size_t memberWords(const Type& m) {return size_t(m.rows)*4*elements(m);}
static size_t structWords(const Type& t) {size_t n=0;for(const auto& m:t.members)n+=memberWords(m);return n;}
Runtime::Runtime(std::shared_ptr<Description> description):dataOwner_(std::move(description)),data_(*dataOwner_) {
    for(const auto& p:data_.parameters) {
        const auto& t=p.value.type;
        Slot slot;slot.count=uint32_t(p.value.words.size());slot.elements=t.elements;
        slot.plain=!structType(t) && numeric(t) && t.type==Float && t.rows<=255 && t.columns>=1 && t.columns<=4;
        if(slot.plain) {slot.rows=uint8_t(t.rows);slot.columns=uint8_t(t.columns);}
        values_.push_back(slot);
        store_.insert(store_.end(),p.value.words.begin(),p.value.words.end());
        if(texture(t)) textures_.resize(textures_.size()+elements(t));
        if(structType(p.value.type)) try {
            checkStruct(p.value.type);
            if(p.value.words.size()!=structWords(p.value.type)*elements(p.value.type))
                refuse("Runtime::Runtime","Struct storage differs from its member layout: "+p.value.type.name);
        } catch(const Refused&) {valid_=false;}
    }
    placeValues();
}
Runtime::Runtime(const Runtime& base,bool):dataOwner_(base.dataOwner_),data_(*dataOwner_),valid_(base.valid_) {
    copyValuesFrom(base);
}
void Runtime::copyValuesFrom(const Runtime& base) {
    values_=base.values_; store_=base.store_; clock_=base.clock_; textures_=base.textures_;
    placeValues();
}
// Each parameter finds its words and its textures: both follow the order of the description.
void Runtime::placeValues() {
    uint32_t* words=store_.data();std::shared_ptr<void>* held=textures_.data();
    for(size_t i=0;i<values_.size();++i) {
        Slot& s=values_[i];const Type& t=data_.parameters[i].value.type;
        s.words=words;words+=s.count;
        s.held=texture(t)?held:nullptr;
        if(s.held) held+=elements(t);
    }
}
const Value* Runtime::value(Handle h) const {
    if(h.parameter>=data_.parameters.size()) return nullptr;
    const auto& v=data_.parameters[h.parameter].value;
    if(h.element!=UINT32_MAX && !(v.type.elements && h.element<v.type.elements)) return nullptr;
    if(h.member!=UINT32_MAX) {
        // Members exist on a non-array struct or on one element of a struct array.
        if(!structType(v.type) || h.member>=v.type.members.size() || (v.type.elements && h.element==UINT32_MAX)) return nullptr;
        if(h.memberElement!=UINT32_MAX && h.memberElement>=v.type.members[h.member].elements) return nullptr;
    } else if(h.memberElement!=UINT32_MAX) return nullptr;
    return &v;
}
Runtime::Shape Runtime::viewShape(Handle h) const {
    auto* v=value(h); if(!v) return {};
    const Type& src=h.member!=UINT32_MAX?v->type.members[h.member]:v->type;
    Shape s{src.type,src.cls,src.rows,src.columns,src.elements};
    if(h.member!=UINT32_MAX?h.memberElement!=UINT32_MAX:h.element!=UINT32_MAX) s.elements=0;
    return s;
}
Type Runtime::viewType(Handle h) const {
    auto* v=value(h); if(!v) return {};
    if(h.member!=UINT32_MAX) {Type m=v->type.members[h.member];if(h.memberElement!=UINT32_MAX)m.elements=0;return m;}
    Type t=v->type; if(h.element!=UINT32_MAX) t.elements=0; return t;
}
Handle Runtime::getParameterByName(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    const auto found=nameCache_.find(name);
    if(found!=nameCache_.end()) return found->second;
    const Handle h=resolveParameterName(name);
    nameCache_.emplace(name,h);
    return h;
}
Handle Runtime::resolveParameterName(const std::string& name) const {
    // name[index] and name[index].member / name.member, as D3DX9_25 resolves them.
    auto dot=name.find('.'); std::string head=name.substr(0,dot);
    auto bracket=head.find('['); auto base=head.substr(0,bracket);
    for(uint32_t i=0;i<data_.parameters.size();++i) if(data_.parameters[i].value.type.name==base) {
        Handle h{i,UINT32_MAX};
        if(bracket!=std::string::npos) {
            if(head.back()!=']') return {};
            auto digits=head.substr(bracket+1,head.size()-bracket-2);
            if(digits.empty() || digits.find_first_not_of("0123456789")!=std::string::npos || digits.size()>9) return {};
            h=getParameterElement(h,uint32_t(std::stoul(digits))); if(!h) return {};
        }
        if(dot==std::string::npos) return h;
        auto member=name.substr(dot+1);
        // Struct-in-struct members are refused at construction (checkStruct), so a nested
        // name resolves nothing, as D3DX answers for a name the effect lacks.
        if(member.find('.')!=std::string::npos) return {};
        auto mb=member.find('[');
        Handle m=getParameterMember(h,member.substr(0,mb));
        if(mb==std::string::npos || !m) return m;
        if(member.back()!=']') return {};
        auto digits=member.substr(mb+1,member.size()-mb-2);
        if(digits.empty() || digits.find_first_not_of("0123456789")!=std::string::npos || digits.size()>9) return {};
        return getParameterElement(m,uint32_t(std::stoul(digits)));
    } return {};
}
Handle Runtime::getParameterElement(Handle h,uint32_t index) const {
    auto* v=value(h); if(!v) return {};
    if(h.member!=UINT32_MAX) {
        // An array member's element (D3DX9_25: GetParameterElement(UserData.uvMatrix, i)).
        Handle e=h; e.memberElement=index;
        return h.memberElement==UINT32_MAX && index<v->type.members[h.member].elements?e:Handle{};
    }
    return h.element==UINT32_MAX && index<v->type.elements?Handle{h.parameter,index}:Handle{};
}
Handle Runtime::getParameterMember(Handle h,uint32_t index) const {
    if(h.member!=UINT32_MAX) return {};
    Handle m{h.parameter,h.element,index,UINT32_MAX}; return value(m)?m:Handle{};
}
Handle Runtime::getParameterMember(Handle h,const std::string& name) const {
    auto* v=value(h); if(!v || h.member!=UINT32_MAX || !structType(v->type)) return {};
    for(uint32_t i=0;i<v->type.members.size();++i) if(v->type.members[i].name==name) return getParameterMember(h,i);
    return {};
}
// Storage words in D3DX's packed value order, with each component's numeric type.
std::vector<Runtime::Component> Runtime::components(Handle h) const try {
    auto* v=value(h);
    if(!v) return {};
    const auto& t=v->type;std::vector<Component> result;
    uint32_t first=h.element==UINT32_MAX?0:h.element,last=h.element==UINT32_MAX?elements(t):first+1;
    if(structType(t)) {
        checkStruct(t);
        const size_t stride=structWords(t);
        for(uint32_t e=first;e<last;++e) {
            size_t offset=e*stride;
            for(uint32_t m=0;m<t.members.size();++m) {
                const auto& mt=t.members[m];
                if(h.member==UINT32_MAX || h.member==m)
                    for(uint32_t me=0;me<elements(mt);++me) if(h.memberElement==UINT32_MAX || h.memberElement==me)
                        for(uint32_t r=0;r<mt.rows;++r) for(uint32_t c=0;c<mt.columns;++c)
                            result.push_back({offset+(me*mt.rows+r)*4+c,mt.type});
                offset+=memberWords(mt);
            }
        }
    } else {
        if(!numeric(t)) return {};
        for(uint32_t e=first;e<last;++e) for(uint32_t r=0;r<t.rows;++r) for(uint32_t c=0;c<t.columns;++c)
            result.push_back({(e*t.rows+r)*4+c,t.type});
    }
    if(!result.empty() && result.back().word>=values_[h.parameter].size()) refuse("Runtime::components","Malformed numeric parameter storage");
    return result;
} catch(const Refused&) {return {};} // The typed accessors and Set/GetValue then fail.
int64_t Runtime::packedPlace(uint32_t parameter,uint32_t word) const {
    const Handle whole{parameter,UINT32_MAX,UINT32_MAX,UINT32_MAX};
    const Value* v=value(whole);
    if(!v || word>=values_[parameter].size()) return -1;
    const Type& t=v->type;
    if(!structType(t)) return numeric(t) && t.columns && word%4<t.columns?int64_t(word/4)*t.columns+word%4:-1;
    Handle one=whole;one.element=t.elements?0:UINT32_MAX;
    const auto parts=components(one);const size_t stride=structWords(t);
    if(parts.empty() || !stride) return -1;
    for(size_t i=0;i<parts.size();++i) if(parts[i].word==word%stride) return int64_t(word/stride*parts.size()+i);
    return -1;
}
static size_t parameterBytes(const Type& t) {
    if(numeric(t))return size_t(t.rows)*t.columns*4*elements(t);
    if(t.cls==5) {size_t count=0;for(const auto& member:t.members)count+=parameterBytes(member);return count*elements(t);}
    if(t.type>=Sampler && t.type<=14)return 0;
    return sizeof(void*)*elements(t);
}
bool Runtime::getParameterDesc(Handle h,ParameterDesc& desc) const {
    auto* v=value(h); if(!v) return false;
    desc.type=viewType(h);
    if(desc.type.cls==5)desc.type.rows=desc.type.columns=0;
    const bool member=h.member!=UINT32_MAX;
    desc.semantic=member?std::string():v->semantic;desc.flags=member?0:data_.parameters[h.parameter].flags;
    desc.annotations=member?0:uint32_t(data_.parameters[h.parameter].annotations.size());
    desc.bytes=uint32_t(parameterBytes(desc.type));
    return true;
}
const Value* Runtime::getAnnotation(Handle h,const std::string& name) const {
    if(!value(h) || h.member!=UINT32_MAX) return nullptr;for(const auto& v:data_.parameters[h.parameter].annotations) if(v.type.name==name) return &v;return nullptr;
}
const Value* Runtime::getAnnotation(Handle h,uint32_t index) const {
    if(!value(h) || h.member!=UINT32_MAX || index>=data_.parameters[h.parameter].annotations.size()) return nullptr;
    return &data_.parameters[h.parameter].annotations[index];
}
int Runtime::getTechniqueByName(const std::string& name) const {
    for(size_t i=0;i<data_.techniques.size();++i) if(data_.techniques[i].name==name) return int(i);return -1;
}
int Runtime::findNextValidTechnique(int previous,Callbacks& callbacks) const {
    if(previous < -1 || previous>=int(data_.techniques.size())) return -1;
    for(size_t i=size_t(previous+1);i<data_.techniques.size();++i) {
        bool valid=!data_.techniques[i].passes.empty();
        for(const auto& p:data_.techniques[i].passes) if(!callbacks.validate(p,data_)) {valid=false;break;}
        if(valid) return int(i);
    } return -1;
}
// [CHOSEN, not recovered] What a draw sets are float parameters: their rows are copied as they are, four words to a row, with no conversion and no
// memory of its own. A write that changes nothing leaves the version alone, so the constants made from it stay good. `rowOf` gives row `i`.
template<class Row> bool Runtime::setRows(Slot& slot,uint32_t element,size_t rows,uint32_t columns,const Row& rowOf) {
    const size_t first=element==UINT32_MAX?0:size_t(element)*slot.rows*4;
    if(!rows || first+(rows-1)*4+columns>slot.count) return false;
    uint32_t* out=slot.words+first;bool changed=false;uint32_t room[4];
    for(size_t i=0;i<rows;++i,out+=4) {
        const void* from=rowOf(i,room);
        if(std::memcmp(out,from,columns*4)) {std::memcpy(out,from,columns*4);changed=true;}
    }
    if(changed) slot.version=++clock_;
    return true;
}
// The same for rows of four floats that follow each other in `data`: matrices, and most arrays.
bool Runtime::setFullRows(Slot& slot,uint32_t element,size_t rows,const void* data) {
    const size_t first=element==UINT32_MAX?0:size_t(element)*slot.rows*4;
    if(!rows || first+rows*4>slot.count) return false;
    uint32_t* const out=slot.words+first;
    if(std::memcmp(out,data,rows*16)) {std::memcpy(out,data,rows*16);slot.version=++clock_;}
    return true;
}
// Typed scalar/array/vector/matrix access. D3DX9_25 refuses it on a whole struct or struct
// element (only members and Set/GetValue reach struct storage).
bool Runtime::setNumeric(Handle h,uint32_t type,const void* data,size_t n) {
    if(Slot* const slot=type==Float && n && data?plainSlot(h):nullptr) {
        const uint32_t columns=slot->columns;const uint8_t* const from=static_cast<const uint8_t*>(data);
        if(n>size_t(slot->rows)*columns*(h.element==UINT32_MAX?std::max(1u,slot->elements):1)) return false;
        if(columns==4 && n%4==0) return setFullRows(*slot,h.element,n/4,from);
        if(n%columns==0) return setRows(*slot,h.element,n/columns,columns,[&](size_t i,uint32_t*) {return from+i*columns*4;});
        if(n<columns) return setRows(*slot,h.element,1,uint32_t(n),[&](size_t,uint32_t*) {return from;});
    }
    if(!numeric(viewShape(h))) return false;
    // [CHOSEN, not recovered] M13: a whole or one-element numeric parameter (no struct member) writes its words without building the component list
    // (one heap allocation per setter call before). Same word order, same refusals as components().
    // 2026-12-23: on by default (it needs nothing of the pass plan); BF2_DX_NOFASTSET=1 = the old path with the component list.
    static const bool fastSet=std::getenv("BF2_DX_NOFASTSET")==nullptr;
    if(fastSet && h.member==UINT32_MAX) {
        auto* v=value(h);
        if(v && !structType(v->type) && numeric(v->type)) {
            const auto& t=v->type;
            const uint32_t first=h.element==UINT32_MAX?0:h.element,last=h.element==UINT32_MAX?elements(t):first+1;
            const size_t per=size_t(t.rows)*t.columns,count=(last-first)*per;
            if(!count || n>count || (!data && n)) return false;
            if(((size_t(last-1)*t.rows+t.rows-1)*4+t.columns-1)>=values_[h.parameter].size()) return false;
            auto* p=static_cast<const uint8_t*>(data);auto& dst=values_[h.parameter];bool changed=false;
            for(size_t i=0;i<n;++i) {
                const size_t e=first+i/per,rc=i%per;
                const size_t slot=(e*t.rows+rc/t.columns)*4+rc%t.columns;
                uint32_t w;std::memcpy(&w,p+i*4,4);w=word(number(w,type),t.type);
                if(dst[slot]!=w) {dst[slot]=w;changed=true;}
            }
            if(changed) dst.version=++clock_;
            return true;
        }
    }
    auto indices=components(h);if(indices.empty() || n>indices.size() || (!data && n)) return false;
    auto* p=static_cast<const uint8_t*>(data);auto& dst=values_[h.parameter];dst.version=++clock_;
    for(size_t i=0;i<n;++i) {uint32_t w;std::memcpy(&w,p+i*4,4);dst[indices[i].word]=word(number(w,type),indices[i].type);}return true;
}
bool Runtime::getNumeric(Handle h,uint32_t type,void* data,size_t n) const {
    if(!numeric(viewShape(h))) return false;
    auto indices=components(h);if(indices.empty() || n>indices.size() || (!data && n)) return false;
    auto* p=static_cast<uint8_t*>(data);const auto& src=values_[h.parameter];
    for(size_t i=0;i<n;++i) {auto w=word(number(src[indices[i].word],indices[i].type),type);std::memcpy(p+i*4,&w,4);}return true;
}
bool Runtime::setFloat(Handle h,float v) {return setNumeric(h,Float,&v,1);}
bool Runtime::getFloat(Handle h,float& v) const {return getNumeric(h,Float,&v,1);}
bool Runtime::setInt(Handle h,int32_t v) {return setNumeric(h,Int,&v,1);}
bool Runtime::getInt(Handle h,int32_t& v) const {return getNumeric(h,Int,&v,1);}
bool Runtime::setBool(Handle h,bool v) {int32_t i=v;return setNumeric(h,Bool,&i,1);}
bool Runtime::getBool(Handle h,bool& v) const {int32_t i;if(!getNumeric(h,Bool,&i,1))return false;v=i!=0;return true;}
bool Runtime::setFloatArray(Handle h,const float* p,size_t n) {return setNumeric(h,Float,p,n);}
bool Runtime::getFloatArray(Handle h,float* p,size_t n) const {return getNumeric(h,Float,p,n);}
bool Runtime::setIntArray(Handle h,const int32_t* p,size_t n) {return setNumeric(h,Int,p,n);}
bool Runtime::getIntArray(Handle h,int32_t* p,size_t n) const {return getNumeric(h,Int,p,n);}
bool Runtime::setBoolArray(Handle h,const int32_t* p,size_t n) {return setNumeric(h,Bool,p,n);}
bool Runtime::getBoolArray(Handle h,int32_t* p,size_t n) const {return getNumeric(h,Bool,p,n);}
bool Runtime::setVector(Handle h,const std::array<float,4>& v) {
    if(Slot* const slot=plainSlot(h))
        return slot->rows==1 && setRows(*slot,h.element,1,slot->columns,[&](size_t,uint32_t*) {return v.data();});
    auto t=viewShape(h);return value(h) && t.rows==1 && t.columns<=4 && setNumeric(h,Float,v.data(),t.columns);
}
bool Runtime::getVector(Handle h,std::array<float,4>& v) const {
    auto t=viewShape(h);if(!value(h) || t.rows!=1 || t.columns>4) return false;v={};return getNumeric(h,Float,v.data(),t.columns);
}
bool Runtime::setVectorArray(Handle h,const float* p,size_t n) {
    if(Slot* const slot=n && p?plainSlot(h):nullptr) {
        if(slot->rows!=1 || n>(h.element==UINT32_MAX?std::max(1u,slot->elements):1)) return false;
        return slot->columns==4?setFullRows(*slot,h.element,n,p):setRows(*slot,h.element,n,slot->columns,[&](size_t i,uint32_t*) {return p+i*4;});
    }
    auto t=viewShape(h);if(!value(h) || !p || !numeric(t) || t.rows!=1 || t.columns>4 || n>elements(t))return false;
    std::vector<float> packed;for(size_t i=0;i<n;++i)for(uint32_t c=0;c<t.columns;++c)packed.push_back(p[i*4+c]);
    return setNumeric(h,Float,packed.data(),packed.size());
}
bool Runtime::getVectorArray(Handle h,float* p,size_t n) const {
    auto t=viewShape(h);if(!value(h) || !p || !numeric(t) || t.rows!=1 || t.columns>4 || n>elements(t))return false;
    std::vector<float> packed(n*t.columns);if(!getNumeric(h,Float,packed.data(),packed.size()))return false;
    std::fill(p,p+n*4,0);for(size_t i=0;i<n;++i)for(uint32_t c=0;c<t.columns;++c)p[i*4+c]=packed[i*t.columns+c];return true;
}
bool Runtime::setMatrix(Handle h,const float* m,bool transpose) {return setMatrixArray(h,m,1,transpose);}
bool Runtime::getMatrix(Handle h,float* m,bool transpose) const {return getMatrixArray(h,m,1,transpose);}
bool Runtime::setMatrixArray(Handle h,const float* m,size_t n,bool transpose) {
    auto t=viewShape(h);if(!value(h) || !m || !numeric(t) || t.cls<2 || t.rows>4 || t.columns>4) return false;
    if(n>elements(t)) return false;
    if(Slot* const slot=n?plainSlot(h):nullptr) {
        const uint32_t rows=t.rows,columns=t.columns;
        if(rows==4 && columns==4 && !transpose) return setFullRows(*slot,h.element,n*4,m);
        return setRows(*slot,h.element,n*rows,columns,[&](size_t i,uint32_t* room)->const void* {
            const float* from=m+i/rows*16;const size_t r=i%rows;
            if(!transpose) return from+r*4;
            for(uint32_t c=0;c<columns;++c) std::memcpy(room+c,from+c*4+r,4);
            return room;
        });
    }
    std::vector<float> packed;for(size_t e=0;e<n;++e) for(uint32_t r=0;r<t.rows;++r) for(uint32_t c=0;c<t.columns;++c)
        packed.push_back(m[e*16+(transpose?c*4+r:r*4+c)]);
    return setNumeric(h,Float,packed.data(),packed.size());
}
bool Runtime::getMatrixArray(Handle h,float* m,size_t n,bool transpose) const {
    auto t=viewShape(h);if(!value(h) || !m || !numeric(t) || t.cls<2 || t.rows>4 || t.columns>4) return false;
    if(n>elements(t)) return false;
    std::vector<float> packed(n*t.rows*t.columns);if(!getNumeric(h,Float,packed.data(),packed.size()))return false;
    std::fill(m,m+n*16,0);size_t i=0;
    for(size_t e=0;e<n;++e) for(uint32_t r=0;r<t.rows;++r) for(uint32_t c=0;c<t.columns;++c)
        m[e*16+(transpose?c*4+r:r*4+c)]=packed[i++];return true;
}
// All of a struct or of an array of them, or one element: the lights of a draw. False for a struct that components() refuses.
bool Runtime::setStruct(Handle h,const void* data,size_t bytes) {
    Slot& s=values_[h.parameter];const Type& t=data_.parameters[h.parameter].value.type;
    auto known=structParts_.find(h.parameter);
    if(known==structParts_.end()) {
        Handle one=h;one.element=t.elements?0:UINT32_MAX;
        known=structParts_.emplace(h.parameter,components(one)).first;
    }
    const auto& parts=known->second;const size_t stride=structWords(t);
    const uint32_t first=h.element==UINT32_MAX?0:h.element,count=h.element==UINT32_MAX?elements(t):1;
    if(parts.empty() || first+count>elements(t) || (first+count)*stride>s.count || bytes<count*parts.size()*4) return false;
    const uint8_t* from=static_cast<const uint8_t*>(data);bool changed=false;
    for(uint32_t e=first;e<first+count;++e) for(const Component& c:parts) {
        uint32_t w;std::memcpy(&w,from,4);from+=4;
        if(c.type==Bool) w=w!=0;
        uint32_t& to=s.words[e*stride+c.word];
        if(to!=w) {to=w;changed=true;}
    }
    if(changed) s.version=++clock_;
    return true;
}
bool Runtime::setValue(Handle h,const void* data,size_t bytes) {
    if(Slot* const slot=data?plainSlot(h):nullptr) {
        const size_t rows=size_t(slot->rows)*(h.element==UINT32_MAX?std::max(1u,slot->elements):1);const uint32_t columns=slot->columns;
        if(bytes<rows*columns*4) return false;
        const uint8_t* from=static_cast<const uint8_t*>(data);
        return columns==4?setFullRows(*slot,h.element,rows,from):setRows(*slot,h.element,rows,columns,[&](size_t i,uint32_t*) {return from+i*columns*4;});
    }
    if(data && h.parameter<values_.size() && h.member==UINT32_MAX && structType(data_.parameters[h.parameter].value.type) && value(h)) return setStruct(h,data,bytes);
    auto indices=components(h);if(indices.empty() || !data || bytes<indices.size()*4)return false;
    values_[h.parameter].version=++clock_;
    for(size_t i=0;i<indices.size();++i) {
        uint32_t w;std::memcpy(&w,static_cast<const uint8_t*>(data)+i*4,4);
        values_[h.parameter][indices[i].word]=indices[i].type==Bool?uint32_t(w!=0):w;
    }return true;
}
bool Runtime::getValue(Handle h,void* data,size_t bytes) const {
    auto indices=components(h);if(indices.empty() || !data || bytes<indices.size()*4)return false;
    for(size_t i=0;i<indices.size();++i)std::memcpy(static_cast<uint8_t*>(data)+i*4,&values_[h.parameter][indices[i].word],4);return true;
}
bool Runtime::setTexture(Handle h,std::shared_ptr<void> ptr) {
    auto* const held=const_cast<std::shared_ptr<void>*>(heldTexture(h));if(!held)return false;*held=std::move(ptr);return true;
}
const std::shared_ptr<void>* Runtime::heldTexture(Handle h) const {
    if(h.parameter>=values_.size() || h.member!=UINT32_MAX || h.memberElement!=UINT32_MAX) return nullptr;
    const Slot& s=values_[h.parameter];
    return h.element==UINT32_MAX?s.held:s.held && h.element<s.elements?s.held+h.element:nullptr;
}
bool Runtime::getTexture(Handle h,std::shared_ptr<void>& ptr) const {
    auto* const held=heldTexture(h);if(!held)return false;ptr=*held;return true;
}

static void markKnown(uint32_t set,size_t first,size_t extent,Registers& regs);
static void store(uint32_t set,size_t dst,double n,Registers& regs);
// [CHOSEN, not recovered] HLSL SM2/SM3 struct constants (D3DX9_25 oracle, matrix-oracle.c): each
// member starts a register; per member element a vector/scalar takes one register, a
// column-major matrix (CTAB class 3) one register per column holding that column's rows, a
// row_major matrix (class 2) one register per row; elements follow each other, and the CTAB
// register count trims unused trailing registers (D3DX uploads only those).
template<class Stored> static void putStructBinding(const Binding& binding,const Value& v,const Stored& words,Registers& regs) {
    const auto& t=binding.type;
    if(binding.set!=2) refuse("Runtime::mapConstants","Struct CTAB binding outside the float registers: "+t.name);
    if(v.type.members.size()!=t.members.size()) refuse("Runtime::mapConstants","Struct parameter/CTAB member mismatch: "+t.name);
    checkStruct(v.type);
    for(size_t m=0;m<t.members.size();++m) {
        const auto& c=t.members[m]; const auto& p=v.type.members[m];
        if(c.name!=p.name || c.cls>3 || c.rows!=p.rows || c.columns!=p.columns || std::max(1u,c.elements)!=elements(p))
            refuse("Runtime::mapConstants","Struct CTAB member layout: "+t.name+"."+c.name);
    }
    const size_t first=binding.index,extent=binding.count,stride=structWords(v.type);
    markKnown(binding.set,first*4,extent*4,regs);
    size_t reg=first;
    for(uint32_t e=0;e<elements(t) && reg<first+extent;++e) {
        size_t offset=e*stride;
        for(size_t m=0;m<t.members.size() && reg<first+extent;++m) {
            const auto& mt=v.type.members[m];
            const bool columns=t.members[m].cls==3; // registers are columns; otherwise rows
            const uint32_t vectors=columns?mt.columns:mt.rows,width=columns?mt.rows:mt.columns;
            for(uint32_t me=0;me<elements(mt);++me) for(uint32_t j=0;j<vectors && reg<first+extent;++j,++reg)
                for(uint32_t k=0;k<width;++k) {
                    const size_t src=offset+(me*mt.rows+(columns?k:j))*4+(columns?j:k);
                    if(src>=words.size()) refuse("Runtime::mapConstants","Struct storage shorter than its CTAB: "+t.name);
                    store(binding.set,reg*4+k,number(words[src],mt.type),regs);
                }
            offset+=memberWords(mt);
        }
    }
}
static void markKnown(uint32_t set,size_t first,size_t extent,Registers& regs) {
    if(first+extent>65536) refuse("Runtime::mapConstants","Register bound exceeded");
    auto mark=[&](auto& r,auto& known) {r.resize(std::max(r.size(),first+extent));known.resize(r.size());std::fill(known.begin()+first,known.begin()+first+extent,1);};
    if(set==2) mark(regs.f,regs.knownF); else if(set==1) mark(regs.i,regs.knownI); else if(set==0) mark(regs.b,regs.knownB);
    else refuse("Runtime::mapConstants","Unknown register set");
}
static void store(uint32_t set,size_t dst,double n,Registers& regs) {
    if(set==2) regs.f[dst]=float(n); else if(set==1) regs.i[dst]=integer(n); else regs.b[dst]=n!=0;
}
template<class Stored> static void putBinding(const Binding& binding,const Value& v,const Stored& words,Registers& regs) {
    const auto& t=binding.type;
    if(structType(v.type) && structType(t)) return putStructBinding(binding,v,words,regs);
    if(!numeric(v.type) || !numeric(t)) refuse("Runtime::mapConstants","Non-numeric CTAB binding: "+t.name);
    bool columns=t.cls==3;
    uint32_t vectors=(t.cls==2 || t.cls==3)?(columns?t.columns:t.rows):t.rows;
    uint32_t width=columns?t.rows:t.columns;
    size_t first=binding.set==0?binding.index:size_t(binding.index)*4;
    size_t extent=binding.set==0?binding.count:size_t(binding.count)*4;
    if(first+extent>65536) refuse("Runtime::mapConstants","Register bound exceeded");
    if(binding.set==2) {regs.f.resize(std::max(regs.f.size(),first+extent));regs.knownF.resize(regs.f.size());std::fill(regs.knownF.begin()+first,regs.knownF.begin()+first+extent,1);}
    else if(binding.set==1) {regs.i.resize(std::max(regs.i.size(),first+extent));regs.knownI.resize(regs.i.size());std::fill(regs.knownI.begin()+first,regs.knownI.begin()+first+extent,1);}
    else if(binding.set==0) {regs.b.resize(std::max(regs.b.size(),first+extent));regs.knownB.resize(regs.b.size());std::fill(regs.knownB.begin()+first,regs.knownB.begin()+first+extent,1);}
    else refuse("Runtime::mapConstants","Unknown register set");
    for(uint32_t e=0;e<elements(t);++e) for(uint32_t r=0;r<vectors;++r) for(uint32_t c=0;c<width;++c) {
        size_t dst=first+(binding.set==0?(e*vectors+r)*width+c:(e*vectors+r)*4+c);
        size_t src=(e*v.type.rows+(columns?c:r))*4+(columns?r:c);
        if(dst>=first+extent) continue;
        if(src>=words.size()) refuse("Runtime::mapConstants","Parameter/CTAB shape mismatch: "+t.name);
        double n=number(words[src],v.type.type);
        if(binding.set==2) regs.f[dst]=float(n);else if(binding.set==1)regs.i[dst]=integer(n);else regs.b[dst]=n!=0;
    }
}
const std::vector<Handle>& Runtime::handlesOf(const Shader& shader) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    auto it=bindingHandles_.find(&shader);
    if(it!=bindingHandles_.end()) return it->second;
    std::vector<Handle> handles;handles.reserve(shader.bindings.size());
    for(const auto& b:shader.bindings) handles.push_back(getParameterByName(b.type.name));
    return bindingHandles_.emplace(&shader,std::move(handles)).first->second;
}
uint64_t Runtime::constantsStamp(const Shader& shader) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    uint64_t stamp=1;
    const auto& handles=handlesOf(shader);
    for(size_t bi=0;bi<handles.size();++bi) if(shader.bindings[bi].set!=3 && handles[bi] && values_[handles[bi].parameter].version>stamp) stamp=values_[handles[bi].parameter].version;
    if(!shader.preshader.instructions.empty()) {
        auto cached=programHandles_.find(&shader.preshader);
        if(cached==programHandles_.end()) {
            std::vector<Handle> inputs;inputs.reserve(shader.preshader.bindings.size());
            for(const auto& b:shader.preshader.bindings) inputs.push_back(getParameterByName(b.type.name));
            cached=programHandles_.emplace(&shader.preshader,std::move(inputs)).first;
        }
        for(const Handle& h:cached->second) if(h && values_[h.parameter].version>stamp) stamp=values_[h.parameter].version;
    }
    return stamp;
}
const Runtime::CopyPlan& Runtime::copyPlanOf(const Shader& shader) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    auto found=copyPlans_.find(&shader);
    if(found!=copyPlans_.end()) return found->second;
    CopyPlan plan;plan.valid=true;
    const auto& handles=handlesOf(shader);
    auto grow=[&](uint32_t set,size_t size) {
        if(set==2 && plan.image.size()<size){plan.image.resize(size,0.0f);plan.known.resize(size,0);}
        else if(set==1 && plan.imageI.size()<size){plan.imageI.resize(size,0);plan.knownI.resize(size,0);}
        else if(set==0 && plan.imageB.size()<size){plan.imageB.resize(size,0);plan.knownB.resize(size,0);}
    };
    for(size_t bi=0;plan.valid && bi<shader.bindings.size();++bi) if(shader.bindings[bi].set!=3) {
        const auto& b=shader.bindings[bi];const auto& t=b.type;
        const Handle h=handles[bi];
        if(!h || b.set>2){plan.valid=false;break;}
        const Value& v=*value(h);const Slot& words=values_[h.parameter];
        auto copy=[&](size_t src,size_t dst,uint32_t type) {
            if(!plan.runs.empty()) {
                CopyRun& last=plan.runs.back();
                if(last.parameter==h.parameter && last.set==b.set && last.type==type && last.source+last.count==src && last.target+last.count==dst){++last.count;return;}
            }
            plan.runs.push_back({h.parameter,uint32_t(src),uint32_t(dst),1,b.set,type});
        };
        if(structType(v.type) && structType(t)) {       // the walk of putStructBinding; what it refuses has no plan
            if(b.set!=2 || v.type.members.size()!=t.members.size() || size_t(b.index)*4+size_t(b.count)*4>65536){plan.valid=false;break;}
            for(size_t m=0;m<t.members.size();++m) {
                const auto& c=t.members[m];const auto& p=v.type.members[m];
                if(structType(p) || !numeric(p) || p.cls==3 || p.rows<1 || p.rows>4 || p.columns<1 || p.columns>4 || c.name!=p.name || c.cls>3 ||
                   c.rows!=p.rows || c.columns!=p.columns || std::max(1u,c.elements)!=elements(p)) plan.valid=false;
            }
            if(!plan.valid) break;
            const size_t begin=b.index,end=begin+b.count,stride=structWords(v.type);
            grow(2,end*4);
            std::fill(plan.known.begin()+begin*4,plan.known.begin()+end*4,1);
            size_t reg=begin;
            for(uint32_t e=0;e<elements(t) && reg<end;++e) {
                size_t offset=e*stride;
                for(size_t m=0;m<t.members.size() && reg<end;++m) {
                    const auto& mt=v.type.members[m];
                    const bool columns=t.members[m].cls==3;
                    const uint32_t vectors=columns?mt.columns:mt.rows,width=columns?mt.rows:mt.columns;
                    for(uint32_t me=0;me<elements(mt);++me) for(uint32_t j=0;j<vectors && reg<end;++j,++reg)
                        for(uint32_t k=0;k<width;++k) {
                            const size_t src=offset+(me*mt.rows+(columns?k:j))*4+(columns?j:k);
                            if(src>=words.size()) plan.valid=false; else copy(src,reg*4+k,mt.type);
                        }
                    offset+=memberWords(mt);
                }
            }
            if(!plan.valid) break;
            continue;
        }
        if(structType(v.type) || structType(t) || !numeric(v.type) || !numeric(t)){plan.valid=false;break;}
        const bool columns=t.cls==3;
        const uint32_t vectors=(t.cls==2 || t.cls==3)?(columns?t.columns:t.rows):t.rows;
        const uint32_t width=columns?t.rows:t.columns;
        const size_t first=b.set==0?b.index:size_t(b.index)*4,extent=b.set==0?b.count:size_t(b.count)*4;
        if(first+extent>65536){plan.valid=false;break;}
        grow(b.set,first+extent);
        std::vector<uint8_t>& known=b.set==2?plan.known:b.set==1?plan.knownI:plan.knownB;
        std::fill(known.begin()+first,known.begin()+first+extent,1);
        for(uint32_t e=0;e<elements(t) && plan.valid;++e) for(uint32_t r=0;r<vectors && plan.valid;++r) for(uint32_t c=0;c<width;++c) {
            const size_t dst=first+(b.set==0?(size_t(e)*vectors+r)*width+c:(size_t(e)*vectors+r)*4+c);
            const size_t src=(size_t(e)*v.type.rows+(columns?c:r))*4+(columns?r:c);
            if(dst>=first+extent) continue;
            if(src>=words.size()){plan.valid=false;break;}
            copy(src,dst,v.type.type);
        }
    }
    for(size_t ci=0;plan.valid && ci<shader.constants.size();++ci) {
        const auto& c=shader.constants[ci];
        const auto kind=c.value.type.type;
        const size_t index=kind==Bool?c.id:size_t(c.id)*4;
        if(index>65536 || c.value.words.size()<(kind==Bool?1u:4u)){plan.valid=false;break;}
        if(kind==Float){grow(2,index+4);for(size_t i=0;i<4;++i){plan.known[index+i]=1;plan.statics.push_back({uint32_t(index+i),bits<float>(c.value.words[i])});}}
        else if(kind==Int){grow(1,index+4);for(size_t i=0;i<4;++i){plan.knownI[index+i]=1;plan.staticsI.push_back({uint32_t(index+i),bits<int32_t>(c.value.words[i])});}}
        else {grow(0,index+1);plan.knownB[index]=1;plan.staticsB.push_back({uint32_t(index),uint8_t(c.value.words[0]!=0)});}
    }
    plan.composed=plan.valid;
    if(!shader.preshader.instructions.empty()) plan.valid=false;
    return copyPlans_.emplace(&shader,std::move(plan)).first->second;
}
Registers Runtime::mapConstants(const Shader& shader) const {
    Registers regs;mapConstantsInto(shader,regs);return regs;
}
void Runtime::mapConstantsInto(const Shader& shader,Registers& regs) const {
    regs.f.clear();regs.i.clear();regs.b.clear();regs.knownF.clear();regs.knownI.clear();regs.knownB.clear();
    static const bool noPlan=std::getenv("BF2_DX_NOCOPYPLAN")!=nullptr;
    if(!noPlan) {
        const CopyPlan& plan=copyPlanOf(shader);
        if(plan.valid) {
            regs.f=plan.image;regs.knownF=plan.known;
            regs.i=plan.imageI;regs.knownI=plan.knownI;
            regs.b.assign(plan.imageB.begin(),plan.imageB.end());regs.knownB=plan.knownB;
            for(const CopyRun& run:plan.runs) {
                const uint32_t* words=&values_[run.parameter][run.source];
                {   // [TEMP denorm] BF2_DX_DENORMLOG=1: a float parameter that holds a denormal (integer bits) is named once. RETIRE-WHEN trunk/leaf constants are understood
                    static const bool log=std::getenv("BF2_DX_DENORMLOG")!=nullptr;
                    static std::set<uint32_t> seen;
                    if(log && run.type==Float) for(uint32_t k=0;k<run.count;++k) {
                        const uint32_t w=words[k];
                        if(w && !(w&0x7F800000u) && seen.insert(run.parameter).second)
                            std::fprintf(stderr,"[TEMP denorm] parameter '%s' word %u = 0x%08X (%g) in a Float parameter, shader stage %u\n",data_.parameters[run.parameter].value.type.name.c_str(),run.source+k,w,double(bits<float>(w)),unsigned(shader.stage));
                    }
                }
                if(run.set==2 && run.type==Float) std::memcpy(&regs.f[run.target],words,size_t(run.count)*4);
                else for(uint32_t k=0;k<run.count;++k) {
                    const double n=number(words[k],run.type);
                    if(run.set==2) regs.f[run.target+k]=float(n);
                    else if(run.set==1) regs.i[run.target+k]=integer(n);
                    else regs.b[run.target+k]=n!=0;
                }
            }
            for(const auto& s:plan.statics) regs.f[s.first]=s.second;
            for(const auto& s:plan.staticsI) regs.i[s.first]=s.second;
            for(const auto& s:plan.staticsB) regs.b[s.first]=s.second!=0;
            return;
        }
    }
    const auto& handles=handlesOf(shader);
    for(size_t bi=0;bi<shader.bindings.size();++bi) if(shader.bindings[bi].set!=3) {
        const auto& b=shader.bindings[bi];
        const Handle h=handles[bi];if(!h)refuse("Runtime::mapConstants","Unknown parameter: "+b.type.name);
        putBinding(b,*value(h),values_[h.parameter],regs);
    }
    if(!shader.preshader.instructions.empty()) {
        regs.f=evaluate(shader.preshader,std::move(regs.f));regs.knownF.resize(regs.f.size());
        for(const auto& inst:shader.preshader.instructions) {
            const auto& op=inst.operands.back();if(op.kind==1)std::fill(regs.knownF.begin()+op.index,regs.knownF.begin()+op.index+inst.elements,1);
        }
    }
    for(const auto& c:shader.constants) {
        auto kind=c.value.type.type;size_t index=kind==Bool?c.id:size_t(c.id)*4;
        if(index>65536)refuse("Runtime::mapConstants","Constant bound exceeded");
        if(kind==Float) {regs.f.resize(std::max(regs.f.size(),index+4));regs.knownF.resize(regs.f.size());for(size_t i=0;i<4;++i){regs.f[index+i]=bits<float>(c.value.words.at(i));regs.knownF[index+i]=1;}}
        else if(kind==Int) {regs.i.resize(std::max(regs.i.size(),index+4));regs.knownI.resize(regs.i.size());for(size_t i=0;i<4;++i){regs.i[index+i]=bits<int32_t>(c.value.words.at(i));regs.knownI[index+i]=1;}}
        else {regs.b.resize(std::max(regs.b.size(),index+1));regs.knownB.resize(regs.b.size());regs.b[index]=c.value.words.at(0)!=0;regs.knownB[index]=1;}
    }
}
Bytes Runtime::packConstants(const Shader& shader,const Registers& regs) const {
    Bytes packed;size_t alignment=1;
    for(uint32_t kind=0;kind<3;++kind)for(const auto& u:shader.uniforms)if(u.kind==kind && !u.constant) {
        size_t width=kind==2?1:16;alignment=std::max(alignment,width);
        while(packed.size()%width)packed.push_back(0);
        for(uint32_t r=0;r<u.count;++r) {
            size_t index=size_t(u.index)+r;
            if(kind==2) {
                if(index>=regs.b.size() || index>=regs.knownB.size() || !regs.knownB[index])refuse("Runtime::packConstants","G4 must supply the current device bool register");
                packed.push_back(regs.b[index]);continue;
            }
            for(uint32_t c=0;c<4;++c) {
                size_t component=index*4+c;uint32_t w=0;
                if(kind==0) {if(component>=regs.f.size() || component>=regs.knownF.size() || !regs.knownF[component])refuse("Runtime::packConstants","G4 must supply the current device float register");w=bits<uint32_t>(regs.f[component]);}
                if(kind==1) {if(component>=regs.i.size() || component>=regs.knownI.size() || !regs.knownI[component])refuse("Runtime::packConstants","G4 must supply the current device int register");w=bits<uint32_t>(regs.i[component]);}
                for(unsigned b=0;b<4;++b)packed.push_back(uint8_t(w>>(b*8)));
            }
        }
    }
    while(packed.size()%alignment)packed.push_back(0);return packed;
}

const Runtime::Preshader& Runtime::preshaderOf(const Program& program) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);
    const auto found=preshaders_.find(&program);
    if(found!=preshaders_.end()) return found->second;
    Preshader& p=preshaders_[&program];
    constexpr uint32_t limit=4096;
    if(program.inputs*4>limit || program.temps>limit || program.literals.size()>limit) return p;
    // the inputs, as putBinding lays them out
    uint32_t inputs=program.inputs*4;
    for(const auto& b:program.bindings) {
        const Handle h=getParameterByName(b.type.name);const auto& t=b.type;
        if(!h || b.set!=2) return p;
        const Value& v=*value(h);
        if(structType(v.type) || structType(t) || !numeric(v.type) || !numeric(t)) return p;
        const bool columns=t.cls==3;
        const uint32_t vectors=(t.cls==2 || t.cls==3)?(columns?t.columns:t.rows):t.rows,width=columns?t.rows:t.columns;
        const size_t first=size_t(b.index)*4,extent=size_t(b.count)*4;
        if(first+extent>limit) return p;
        inputs=std::max(inputs,uint32_t(first+extent));
        for(uint32_t e=0;e<elements(t);++e) for(uint32_t r=0;r<vectors;++r) for(uint32_t c=0;c<width;++c) {
            const size_t dst=first+(size_t(e)*vectors+r)*4+c,src=(size_t(e)*v.type.rows+(columns?c:r))*4+(columns?r:c);
            if(dst>=first+extent) continue;
            if(src>=values_[h.parameter].size()) return p;
            p.loads.push_back({h.parameter,uint32_t(src),uint32_t(dst),v.type.type});
        }
        if(std::find(p.parameters.begin(),p.parameters.end(),h.parameter)==p.parameters.end()) p.parameters.push_back(h.parameter);
    }
    const uint32_t zeros=4,literals=zeros+inputs,temps=literals+uint32_t(program.literals.size());
    p.results=temps+program.temps;
    std::vector<uint8_t> made;                                  // by result
    for(const auto& inst:program.instructions) {
        const uint32_t n=inst.elements;const size_t sources=inst.operands.size()-1;
        if(n<1 || n>4 || inst.operands.size()<2 || inst.operands.size()>4 || !((inst.opcode>=1 && inst.opcode<=23) || (inst.opcode>=25 && inst.opcode<=33))) return p;
        Preshader::Step step={inst.opcode,n,{0,0,0},0,inst.opcode>=25,false};
        for(size_t s=0;s<sources;++s) {
            const Operand& op=inst.operands[s];const uint32_t lanes=step.spread && s==0?1:n;
            if(!op.arrays.empty() || op.index>limit) return p;
            if(op.kind==0 && op.index+lanes<=inputs) step.from[s]=zeros+op.index;
            else if(op.kind==1 && op.index+lanes<=made.size() && std::all_of(made.begin()+op.index,made.begin()+op.index+lanes,[](uint8_t m){return m!=0;})) step.from[s]=p.results+op.index;
            else if(op.kind==2 && op.index+lanes<=program.literals.size()) step.from[s]=literals+op.index;
            else if(op.kind==3 && op.index+lanes<=program.temps) step.from[s]=temps+op.index;
            else return p;
        }
        const Operand& target=inst.operands.back();
        if(!target.arrays.empty() || target.index>limit) return p;
        if(target.kind==1) {
            if(made.size()<target.index+n) made.resize(target.index+n,0);
            std::fill(made.begin()+target.index,made.begin()+target.index+n,uint8_t(1));
            step.to=p.results+target.index;step.result=true;
        } else if(target.kind==3 && target.index+n<=program.temps) step.to=temps+target.index;
        else return p;
        p.steps.push_back(step);
    }
    for(auto& l:p.loads) l.target+=zeros;
    p.row.assign(p.results+made.size()+4,0.0);
    for(size_t i=0;i<program.literals.size();++i) p.row[literals+i]=bits<double>(program.literals[i]);
    for(uint32_t i=0;i<made.size();++i) if(made[i]) p.written.push_back(i);
    p.valid=true;
    return p;
}
uint32_t Runtime::firstWord(const Preshader& p,uint32_t type) const {
    static thread_local std::vector<double> row;
    run(p,row);
    return word(row[p.results],type);
}
void Runtime::run(const Preshader& p,std::vector<double>& row) const {
    row=p.row;
    for(const auto& l:p.loads) row[l.target]=float(number(values_[l.parameter][l.source],l.type));
    for(const auto& s:p.steps) {
        const double* const x=&row[s.from[0]];const double* const y=&row[s.from[1]];const double* const z=&row[s.from[2]];
        const uint32_t n=s.elements;double dst[4]{};
        const auto each=[&](auto&& f) {for(uint32_t j=0;j<n;++j) dst[j]=f(x[s.spread?0:j],y[j],z[j]);};
        switch(s.opcode) {                                      // the arithmetic of evaluate()
            case 1:each([](double a,double,double){return a;});break;
            case 2:each([](double a,double,double){return -a;});break;
            case 3:each([](double a,double,double){return 1/a;});break;
            case 4:each([](double a,double,double){return a-std::floor(a);});break;
            case 5:each([](double a,double,double){return std::exp(a);});break;
            case 6:each([](double a,double,double){return std::log(a);});break;
            case 7:each([](double a,double,double){return 1/std::sqrt(a);});break;
            case 8:each([](double a,double,double){return std::sin(a);});break;
            case 9:each([](double a,double,double){return std::cos(a);});break;
            case 10:each([](double a,double,double){return std::asin(a);});break;
            case 11:each([](double a,double,double){return std::acos(a);});break;
            case 12:each([](double a,double,double){return std::atan(a);});break;
            case 13:case 25:each([](double a,double b,double){return a<b?a:b;});break;
            case 14:case 26:each([](double a,double b,double){return a>b?a:b;});break;
            case 15:case 27:each([](double a,double b,double){return double(a<b);});break;
            case 16:case 28:each([](double a,double b,double){return double(a>=b);});break;
            case 17:case 29:each([](double a,double b,double){return a+b;});break;
            case 18:case 30:each([](double a,double b,double){return a*b;});break;
            case 19:case 31:each([](double a,double b,double){return std::atan2(a,b);});break;
            case 20:case 32:each([](double a,double b,double){return a/b;});break;
            case 21:each([](double a,double b,double c){return a>=0?b:c;});break;
            case 22:each([](double a,double b,double c){return a!=0?b:c;});break;
            default: {                                          // 23, 33: the dot product, in every lane
                double sum=0;
                for(uint32_t k=0;k<n;++k) sum+=x[s.spread?0:k]*y[k];
                for(uint32_t j=0;j<n;++j) dst[j]=sum;
            }
        }
        double* const to=&row[s.to];
        if(s.result) for(uint32_t j=0;j<n;++j) to[j]=float(dst[j]);
        else for(uint32_t j=0;j<n;++j) to[j]=dst[j];
    }
}
std::vector<float> Runtime::evaluate(const Program& program,std::vector<float> output) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    if(program.inputs>65536 || program.temps>65536)refuse("Runtime::evaluate","Preshader register limit");
    Registers inputs;inputs.f.resize(program.inputs*4);
    auto cached=programHandles_.find(&program);
    if(cached==programHandles_.end()) {
        std::vector<Handle> handles;handles.reserve(program.bindings.size());
        for(const auto& b:program.bindings) handles.push_back(getParameterByName(b.type.name));
        cached=programHandles_.emplace(&program,std::move(handles)).first;
    }
    for(size_t bi=0;bi<program.bindings.size();++bi) {
        const auto& b=program.bindings[bi];const Handle h=cached->second[bi];
        if(!h)refuse("Runtime::evaluate","Unknown preshader input: "+b.type.name);
        putBinding(b,*value(h),values_[h.parameter],inputs);
    }
    std::vector<double> temps(program.temps);
    // Opcode/operand enums follow MojoShader ad5dff8; upstream arithmetic is the reference.
    for(const auto& inst:program.instructions) {
        if(inst.elements<1 || inst.elements>4 || inst.operands.size()<2 || inst.operands.size()>4)
            refuse("Runtime::evaluate","Malformed preshader instruction");
        bool scalar=inst.opcode>=25;double src[3][4]{};uint32_t n=inst.elements;
        auto read=[&](const Operand& op,uint32_t lane)->double {
            size_t i=size_t(op.index)+lane;
            if(i>65536)refuse("Runtime::evaluate","Operand register bound");
            if(!op.arrays.empty()) {
                if(op.kind!=0)refuse("Runtime::evaluate","Indirect non-input operand");
                size_t base=(op.index>>4)*4+((op.index>>2)&3);
                if(base>=inputs.f.size())refuse("Runtime::evaluate","Indirect input bound");
                int32_t ix=bits<int32_t>(inputs.f[base]);
                for(auto a:op.arrays) {int64_t addr=int64_t(a)+ix;if(addr<0 || size_t(addr)>=inputs.f.size())refuse("Runtime::evaluate","Indirect array bound");ix=bits<int32_t>(inputs.f[size_t(addr)]);}
                return ix;
            }
            if(op.kind==0) {if(i>=inputs.f.size())refuse("Runtime::evaluate","Input bound");return inputs.f[i];}
            if(op.kind==1) {if(i>=output.size())output.resize(i+1);return output[i];}
            if(op.kind==2) {if(i>=program.literals.size())refuse("Runtime::evaluate","Literal bound");return bits<double>(program.literals[i]);}
            if(op.kind==3) {if(i>=temps.size())refuse("Runtime::evaluate","Temporary bound");return temps[i];}
            refuse("Runtime::evaluate","Unknown operand");
        };
        for(size_t s=0;s+1<inst.operands.size();++s) for(uint32_t j=0;j<n;++j)src[s][j]=read(inst.operands[s],scalar && s==0?0:j);
        double dst[4]{};
        for(uint32_t j=0;j<n;++j) {double a=src[0][j],b=src[1][j],c=src[2][j];
            switch(inst.opcode) {
                case 1:dst[j]=a;break;case 2:dst[j]=-a;break;case 3:dst[j]=1/a;break;
                case 4:dst[j]=a-std::floor(a);break;case 5:dst[j]=std::exp(a);break;case 6:dst[j]=std::log(a);break;
                case 7:dst[j]=1/std::sqrt(a);break;case 8:dst[j]=std::sin(a);break;case 9:dst[j]=std::cos(a);break;
                case 10:dst[j]=std::asin(a);break;case 11:dst[j]=std::acos(a);break;case 12:dst[j]=std::atan(a);break;
                case 13:case 25:dst[j]=a<b?a:b;break;case 14:case 26:dst[j]=a>b?a:b;break;
                case 15:case 27:dst[j]=a<b;break;case 16:case 28:dst[j]=a>=b;break;
                case 17:case 29:dst[j]=a+b;break;case 18:case 30:dst[j]=a*b;break;
                case 19:case 31:dst[j]=std::atan2(a,b);break;case 20:case 32:dst[j]=a/b;break;
                case 21:dst[j]=a>=0?b:c;break;
                case 22:dst[j]=a!=0?b:c;break; // MOVC: a non-zero selector picks the second operand
                case 23:case 33:for(uint32_t k=0;k<n;++k)dst[j]+=src[0][k]*src[1][k];break; // DOT (scalar form: lane 0 broadcast)
                default:refuse("Runtime::evaluate","Unsupported preshader opcode "+std::to_string(inst.opcode));
            }
        }
        const auto& target=inst.operands.back();size_t end=size_t(target.index)+n;
        if(end>65536 || !target.arrays.empty())refuse("Runtime::evaluate","Output register bound");
        if(target.kind==1) {if(output.size()<end)output.resize(end);for(uint32_t j=0;j<n;++j)output[target.index+j]=float(dst[j]);}
        else if(target.kind==3) {if(temps.size()<end)refuse("Runtime::evaluate","Temporary output bound");for(uint32_t j=0;j<n;++j)temps[target.index+j]=dst[j];}
        else refuse("Runtime::evaluate","Invalid preshader destination");
    }return output;
}
bool Runtime::inputsOf(const Value& state,std::vector<uint32_t>& out) const {
    out.clear();
    auto add=[&](const std::string& name) {const Handle h=getParameterByName(name);if(h)out.push_back(h.parameter);return bool(h);};
    if(state.expressionType==1) return add(state.reference);
    if(state.expressionType!=0) return false;
    for(const auto& b:state.program.bindings) if(!add(b.type.name)) return false;
    return true;
}
Value Runtime::evaluate(const Value& value) const {
    if(value.expression.empty()) return value;
    if(value.expressionType==1) {
        auto h=getParameterByName(value.reference);if(!h)refuse("Runtime::evaluate","Unknown state reference: "+value.reference);
        const Value& source=*this->value(h);
        Value v;v.type=source.type;v.semantic=source.semantic;v.text=source.text;v.reference=source.reference;v.expressionType=source.expressionType;
        v.expression=source.expression;v.stateIds=source.stateIds;v.states=source.states; // not the program: it is large and never read from a result
        const Slot& s=values_[h.parameter];v.words.assign(s.words,s.words+s.count);return v;
    }
    if(value.expressionType!=0)refuse("Runtime::evaluate","Unsupported state expression type");
    if(value.program.instructions.empty())refuse("Runtime::evaluate","Missing state expression IR");
    auto output=evaluate(value.program);
    Value v;v.type=value.type;v.semantic=value.semantic;v.text=value.text;v.reference=value.reference;v.expressionType=value.expressionType;
    v.stateIds=value.stateIds;v.states=value.states; // the copy without the expression and the program, as before
    v.words.assign(std::max<size_t>(4,output.size()),0);
    for(size_t i=0;i<output.size();++i)v.words[i]=word(output[i],value.type.type);return v;
}
const Shader* Runtime::resolveShader(uint32_t object,uint32_t depth) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    if(depth>16)refuse("Runtime::resolveShader","Selector recursion");
    if(shaderIndex_.empty()) for(size_t i=0;i<data_.shaders.size();++i) shaderIndex_.emplace(data_.shaders[i].object,i); // first record wins, as find_if did
    const auto found=shaderIndex_.find(object);
    const auto it=found==shaderIndex_.end()?data_.shaders.end():data_.shaders.begin()+std::ptrdiff_t(found->second);
    if(it==data_.shaders.end())refuse("Runtime::resolveShader","Missing shader object "+std::to_string(object));
    if(!it->selectorKind)return it->bytecode.empty() && it->msl.empty()?nullptr:&*it;
    if(it->selectorParameter>=values_.size())refuse("Runtime::resolveShader","Bad selector parameter");
    uint32_t element=it->selectorElement;
    if(it->selectorKind==1) {
        auto result=evaluate(it->preshader);if(result.empty() || !std::isfinite(result[0]) || result[0]<0 || result[0]>=values_[it->selectorParameter].size())
            refuse("Runtime::resolveShader","Shader selector out of range");element=uint32_t(result[0]);
    }
    if(element>=values_[it->selectorParameter].size())refuse("Runtime::resolveShader","Shader element out of range");
    return resolveShader(values_[it->selectorParameter][element],depth+1);
}
void Runtime::applySampler(const Value& original,uint32_t stage,uint32_t slot,Callbacks& callbacks) const {
    // Most samplers have no expression anywhere: use them in place instead of copying the value and its states per draw.
    bool plain=original.expression.empty();
    for(size_t i=0;plain && i<original.states.size();++i) plain=original.states[i].expression.empty();
    Value copy;
    if(!plain) copy=evaluate(original);
    const Value& sampler=plain?original:copy;
    if(sampler.type.type<Sampler || sampler.type.type>14)refuse("Runtime::applySampler","Non-sampler reference");
    std::shared_ptr<void> ptr;
    for(size_t i=0;i<sampler.states.size();++i) {
        if(!plain) copy.states[i]=evaluate(copy.states[i]);
        if(sampler.stateIds.at(i)==4) {
            const auto& v=sampler.states[i];Handle h;
            if(!v.reference.empty())h=getParameterByName(v.reference);
            else if(!v.words.empty() && v.words[0]<data_.objects.size())h=getParameterByName(data_.objects[v.words[0]]);
            if(h) {if(!getTexture(h,ptr))refuse("Runtime::applySampler","Texture reference has wrong type");}
            else if(!v.words.empty() && v.words[0]!=0)refuse("Runtime::applySampler","Unknown texture object");
        }
    }callbacks.sampler(stage,slot,sampler,ptr);
}
bool Runtime::applyPass(uint32_t technique,uint32_t pass,Callbacks& callbacks,const std::vector<uint8_t>* skip) const try {
    if(technique>=data_.techniques.size() || pass>=data_.techniques[technique].passes.size())return false;
    const auto& p=data_.techniques[technique].passes[pass];
    std::vector<const Shader*> shaders;
    size_t stateIndex=0;
    for(const auto& state:p.states) {
        if(skip && stateIndex<skip->size() && (*skip)[stateIndex++]) continue;
        // a state without an expression is its own value: no copy of the whole record
        Value computed;
        if(!state.value.expression.empty()) computed=evaluate(state.value);
        const Value& v=state.value.expression.empty()?state.value:computed;
        if(state.id==146 || state.id==147) {
            const Shader* shader=nullptr;
            if(v.type.cls==4 && !v.words.empty())shader=resolveShader(v.words[0]);
            else if(v.words.empty() || v.words[0]!=0)refuse("Runtime::applyPass","Invalid shader assignment");
            callbacks.shader(state.id==146?VertexShader:PixelShader,shader);if(shader)shaders.push_back(shader);
        } else if(state.id==178) applySampler(v,PixelShader,state.index,callbacks);
        else callbacks.state(state.id,state.index,v);
    }
    for(auto* shader:shaders) {
        static thread_local Registers scratch; // the register vectors keep their capacity from draw to draw
        if(!callbacks.constantsCurrent(*shader,constantsStamp(*shader))) {
            mapConstantsInto(*shader,scratch);
            callbacks.constants(*shader,scratch);
        }
        const auto& handles=handlesOf(*shader);
        for(size_t bi=0;bi<shader->bindings.size();++bi) if(shader->bindings[bi].set==3) {
            const auto& b=shader->bindings[bi];
            const Handle h=handles[bi];if(!h)refuse("Runtime::applyPass","Unknown sampler: "+b.type.name);
            applySampler(*value(h),shader->stage,b.index,callbacks);
        }
    }return true;
} catch(const Refused&) {return false;} // BeginPass/CommitChanges answer D3DERR_INVALIDCALL.
const Shader* Runtime::planShader(uint32_t object,bool& dynamic) const {
    std::lock_guard<std::recursive_mutex> cacheLock(cacheMutex_);   // [CHOSEN, not recovered] M13: lazy caches are filled by whichever thread uses the effect first (draw-list contexts)
    dynamic=false;
    if(shaderIndex_.empty()) for(size_t i=0;i<data_.shaders.size();++i) shaderIndex_.emplace(data_.shaders[i].object,i);
    const auto found=shaderIndex_.find(object);
    if(found==shaderIndex_.end()){dynamic=true;return nullptr;}
    const Shader& s=data_.shaders[found->second];
    if(s.selectorKind){dynamic=true;return nullptr;}
    return s.bytecode.empty() && s.msl.empty()?nullptr:&s;
}
bool Runtime::chosenShader(uint32_t object,const Shader*& chosen,std::vector<uint32_t>& inputs) const {
    inputs.clear();
    for(uint32_t depth=0;depth<=16;++depth) {
        bool selector=false;
        chosen=planShader(object,selector);
        if(!selector)return true;
        const auto found=shaderIndex_.find(object);
        if(found==shaderIndex_.end())return false;
        const Shader& s=data_.shaders[found->second];
        if(s.selectorParameter>=values_.size())return false;
        inputs.push_back(s.selectorParameter);
        uint32_t element=s.selectorElement;
        if(s.selectorKind==1) {
            for(const auto& b:s.preshader.bindings) {const Handle h=getParameterByName(b.type.name);if(!h)return false;inputs.push_back(h.parameter);}
            const auto result=evaluate(s.preshader);
            if(result.empty() || !std::isfinite(result[0]) || result[0]<0)return false;
            element=uint32_t(result[0]);
        }
        if(element>=values_[s.selectorParameter].size())return false;
        object=values_[s.selectorParameter][element];
    }
    return false;
}
} // namespace bf2fx
#endif

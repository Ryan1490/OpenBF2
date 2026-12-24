// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. One vehicle's functional state on the wire
// (Game/Common/OpenBF2Channel.h, MSG_FUNCTIONAL). Byte by byte, little-endian, no engine type.
#pragma once
#include <cctype>
#include <cstddef>
#include <string>
namespace dice { namespace hfe { namespace world { namespace functional {
enum { StateSystems=7, StateVersion=1, StateSize=25 };
inline unsigned char toByte(float v) {
    if (!(v>0)) return 0;
    if (v>=1) return 255;
    const int n=static_cast<int>(v*255+.5f);
    return static_cast<unsigned char>(n<1?1:n>254?254:n);    // only a real 0 stops, only a real 1 is whole
}
inline float fromByte(unsigned char v) { return v==255?1.f:v/255.f; }
struct State {
    unsigned short object=0;        // network id of the vehicle
    unsigned short model=0;         // modelHash of its template: a reused id never inherits a state
    unsigned short broken=0;        // one bit per part
    unsigned char whole=0;          // systems a part stopped
    bool baseline=false;            // the state a joining client finds: shown, not announced
    bool cleared=false;             // nothing left to show for this vehicle
    bool cranking=false;            // the starter of a stopped engine is turning
    unsigned char stages[StateSystems],hp[StateSystems],factor[StateSystems];
    State() { for (int i=0;i<StateSystems;++i) { stages[i]=0;hp[i]=factor[i]=255; } }
    bool neutral() const {
        if (broken || whole) return false;
        for (int i=0;i<StateSystems;++i) if (stages[i] || hp[i]!=255 || factor[i]!=255) return false;
        return true;
    }
    // What a player must feel at once. Small output changes may wait for the next slot.
    bool urgent(const State& o) const {
        if (broken!=o.broken || whole!=o.whole || cranking!=o.cranking) return true;
        for (int i=0;i<StateSystems;++i)
            if (stages[i]!=o.stages[i] || (factor[i]==0)!=(o.factor[i]==0)) return true;
        return false;
    }
    bool same(const State& o) const {
        if (urgent(o)) return false;
        for (int i=0;i<StateSystems;++i) if (hp[i]!=o.hp[i] || factor[i]!=o.factor[i]) return false;
        return true;
    }
};
inline unsigned short modelHash(const std::string& name) {
    unsigned h=2166136261u;
    for (std::size_t i=0;i<name.size();++i)
        h=(h^static_cast<unsigned>(std::tolower(static_cast<unsigned char>(name[i]))))*16777619u;
    return static_cast<unsigned short>(h^(h>>16));
}
inline void encode(const State& s,unsigned char* out) {
    out[0]=StateVersion;
    out[1]=static_cast<unsigned char>((s.baseline?1:0)|(s.cleared?2:0));
    const unsigned short words[3]={s.object,s.model,s.broken};
    for (int i=0;i<3;++i) { out[2+2*i]=static_cast<unsigned char>(words[i]);out[3+2*i]=static_cast<unsigned char>(words[i]>>8); }
    unsigned packed=0;
    for (int i=0;i<StateSystems;++i) packed|=unsigned(s.stages[i]&3)<<(2*i);
    out[8]=static_cast<unsigned char>(packed);out[9]=static_cast<unsigned char>((packed>>8)|(s.cranking?0x40:0));
    out[10]=s.whole;
    for (int i=0;i<StateSystems;++i) { out[11+i]=s.hp[i];out[18+i]=s.factor[i]; }
}
// False for anything encode() cannot have written; out is then unchanged.
inline bool decode(const unsigned char* in,std::size_t size,State& out) {
    if (!in || size<StateSize || in[0]!=StateVersion || (in[1]&~3) || (in[9]&0x80) || (in[10]&0x80)) return false;
    State s;
    s.baseline=(in[1]&1)!=0;s.cleared=(in[1]&2)!=0;
    s.object=static_cast<unsigned short>(in[2]|(in[3]<<8));
    s.model=static_cast<unsigned short>(in[4]|(in[5]<<8));
    s.broken=static_cast<unsigned short>(in[6]|(in[7]<<8));
    s.whole=in[10];s.cranking=(in[9]&0x40)!=0;
    const unsigned packed=in[8]|(unsigned(in[9])<<8);
    for (int i=0;i<StateSystems;++i) {
        s.stages[i]=static_cast<unsigned char>((packed>>(2*i))&3);
        s.hp[i]=in[11+i];s.factor[i]=in[18+i];
        if (s.stages[i]==3 && s.factor[i]!=0) return false;
        if (((s.whole>>i)&1) && s.stages[i]!=3) return false;
    }
    if (s.cranking && s.stages[0]!=3) return false;       // 0 is the engine, FunctionalDamage.h
    out=s;
    return true;
}
} } } }

// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Wire format of one vehicle's functional state.
#include "../BF2/Game/Objects/GameLogicComp/FunctionalNet.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
using namespace dice::hfe::world::functional;
static int failures=0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n",__LINE__,#x);++failures; } } while(0)
int main() {
    State s;
    CHECK(s.neutral());
    s.object=0xBEEF;s.model=modelHash("ch_tnk_type98");s.broken=0x8001;s.whole=1;s.baseline=true;
    s.stages[0]=3;s.factor[0]=0;s.hp[0]=51;
    s.stages[6]=2;s.factor[6]=64;s.hp[6]=80;
    unsigned char wire[52];
    std::memset(wire,0xCC,sizeof(wire));          // the event buffer is not cleared after the payload
    encode(s,wire);
    CHECK(wire[StateSize]==0xCC);
    State r;
    CHECK(decode(wire,sizeof(wire),r));
    CHECK(r.same(s) && r.object==0xBEEF && r.model==s.model && r.broken==0x8001 && r.whole==1 && r.baseline && !r.cleared);
    CHECK(!r.neutral());
    // Refused payloads leave the receiver's state alone.
    State kept;kept.object=7;
    CHECK(!decode(nullptr,52,kept) && !decode(wire,StateSize-1,kept));
    const struct { int at;int value; } bad[]={{0,0},{0,1},{0,3},{0,0xFF},{1,8},{1,0x80},{9,0x80},{9,0xC0},{10,0x81},{10,2},{18,1}};
    for (const auto& b:bad) {
        unsigned char copy[52];std::memcpy(copy,wire,sizeof(copy));
        copy[b.at]=static_cast<unsigned char>(b.value);
        if (decode(copy,sizeof(copy),kept)) { std::printf("byte %d = %d accepted\n",b.at,b.value);++failures; }
    }
    CHECK(kept.object==7 && kept.neutral());
    // Random buffers never crash, and what is accepted encodes back to the same bytes.
    std::srand(4);
    int accepted=0;
    for (int n=0;n<200000;++n) {
        unsigned char noise[52];
        for (auto& b:noise) b=static_cast<unsigned char>(std::rand()>>4);
        if (n&1) { noise[0]=StateVersion;noise[1]&=7;noise[9]&=0x15;noise[8]&=0x55;noise[10]=0; }
        State t;
        if (!decode(noise,sizeof(noise),t)) continue;
        ++accepted;
        unsigned char again[StateSize];encode(t,again);
        CHECK(!std::memcmp(again,noise,StateSize));
    }
    CHECK(accepted>50000);
    for (int i=0;i<256;++i) CHECK(toByte(fromByte(static_cast<unsigned char>(i)))==i);
    CHECK(toByte(.0001f)==1 && toByte(.9999f)==254 && toByte(-1)==0 && toByte(2)==255);
    CHECK(modelHash("CH_tnk_Type98")==modelHash("ch_tnk_type98") && modelHash("ch_tnk_type98")!=modelHash("ustnk_m1a2"));
    {   // the starter travels with a stopped engine only
        State start=s;start.cranking=true;
        CHECK(start.urgent(s) && !start.same(s));
        unsigned char turn[StateSize];encode(start,turn);
        State back;CHECK(decode(turn,StateSize,back) && back.cranking && back.same(start));
        CHECK(decode(wire,sizeof(wire),back) && !back.cranking);
        start.stages[0]=2;start.factor[0]=90;start.whole=0;encode(start,turn);
        CHECK(!decode(turn,StateSize,back));
    }
    {   // that a wrench would help is worth a message of its own
        State work;work.repair=true;
        CHECK(!work.neutral() && work.urgent(State()));
        unsigned char bytes[StateSize];encode(work,bytes);
        State back;CHECK(decode(bytes,StateSize,back) && back.repair && back.same(work));
    }
    State a,b;b.hp[0]=200;b.factor[0]=200;
    CHECK(!a.urgent(b) && !a.same(b));
    b.factor[0]=0;CHECK(a.urgent(b));
    if (!failures) std::printf("Functional net OK: round trip, %d random states, refusals\n",accepted);
    return failures!=0;
}

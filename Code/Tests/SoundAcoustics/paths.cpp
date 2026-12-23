// [CHOSEN, not recovered] #16. Standalone checks, no device or game.
#include "../../BF2/Sound/SoundEngine/Acoustics.h"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace dice::hfe::acoustics;

int main() {
    assert(screen(0,3,0.8f)==0 && screen(3,3,0.8f)==0.8f);
    assert(screen(1,3,0.8f)>0 && screen(1,3,0.8f)<screen(2,3,0.8f));
    assert(screen(2,3,0.8f)<screen(3,3,0.8f));
    assert(screen(1,1,0)==0);
    assert(shock(0)==1 && shock(0.8f)<shock(0.25f) && shock(1)>0);
    assert(duck(0)==1 && duck(0.8f)>shock(0.8f) && duck(1)<1);
    assert(direct(0.8f,true)>direct(0.8f,false) && direct(0,true)==1);
    assert(approach(0.4f,1,0.1f)==0.5f);
    const unsigned key=location(1,0,1,3,0,0,0);
    assert(key!=location(42,0,1,3,0,0,0) && key!=location(1,0,1,3,0,0,1));
    unsigned packed=tag(key,0.5f,2);
    assert((packed&3)==2 && matches(packed,key) && !matches(1,key));
    assert(std::fabs(wall(packed,0.9f)-0.5f)<0.003f);
    assert(wall(0,0.65f)==0.65f && wall(tag(key,0,0),0.7f)==0);
    Room room;
    for (int i=0;i<32;++i) room.observe(0);
    assert(room.level==0 && room.enclosure()==0);
    for (int i=0;i<40;++i) room.observe(i%4==0 ? 1.0f : 0.0f);
    const float street=room.level;
    assert(street>0 && street<0.24f);
    for (int i=0;i<48;++i) room.observe(1);
    assert(room.level>street && room.enclosure()>0.95f);
    for (int i=0;i<100;++i) room.observe(0);
    assert(room.level==0);
    Budget budget;
    assert(!budget.take());
    budget.begin();
    int count=0;
    for (int i=0;i<1000;++i) if(budget.take()) ++count;
    assert(count==4);
    std::puts("OK paths: opening, shelter, shock, duck, moving source, weather, room and 4-ray cap");
}

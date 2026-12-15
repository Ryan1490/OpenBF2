// [CHOSEN, not recovered] Retail fix: Crossing zero preserves the destruction event.
#include "../BF2/Game/Objects/GameLogicComp/ArmorCrossing.h"
#include <cassert>
#include <cstdio>
#include <map>
using namespace dice::hfe::world;
int main() {
    int a=0,b=1,c=2,smoke=3;
    std::map<int,int*> levels={{0,&a},{-1,&b},{-100,&c},{20,&smoke}};
    auto next=[&](float from,float to,int* selected) {
        return crossing::missingZero(levels,from,to,selected);
    };
    assert(next(50,-1,&b)==&a && next(50,-100,&c)==&a);
    assert(!next(50,0,&a) && !next(50,-0.1f,&a));
    assert(!next(0,-1,&b) && !next(-1,-100,&c));
    assert(!next(-1,15,&smoke) && !next(50,10,&smoke));
    assert(!next(10,-10,nullptr));
    levels.erase(0);
    assert(!next(50,-100,&c));
    int calls=0;
    auto first=[&](){++calls;return &a;};
    assert(crossing::create(first)==&a && calls==1);
    calls=0;
    auto retry=[&](){return ++calls==2?&b:nullptr;};
    assert(crossing::create(retry)==&b && calls==2);
    calls=0;
    auto fail=[&]()->int*{++calls;return nullptr;};
    assert(!crossing::create(fail) && calls==2);
    std::puts("Armor crossing OK: 0, negative, floor, repair, absent, single retry");
}

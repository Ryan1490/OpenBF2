#include "../BF2/Animation/BoneAnimation/ActionCatalog.h"
#include <cassert>
#include <cstdio>
using namespace dice::anim::actions;
int main() {
    Catalog t{};
    assert(t.line("@equipment rested 2 1") && !t.line("@equipment rested 1 1"));
    assert(!t.line("@equipment packed 0 2") && !t.line("@equipment wrong 4 0"));
    assert(t.line("custom 1 * 1 0 0 0 first head"));
    assert(t.line("custom 1 2 1 0 0 0 other support"));
    assert(!t.line("custom * 2 1 0 0 0 clash support"));
    assert(!t.line("other * * * * * 4 invalid gesture"));
    assert(!t.line("bad * * * * * * ../file weapon"));
    assert(!t.resolve("custom",{1,2,0,0,0,0}));
    assert(!t.resolve("custom",{1,2,1,1,0,0}));
    auto* r=t.resolve("CUSTOM",{1,2,1,0,0,0});
    assert(r && r->mask==Support && t.resolve("custom",{1,0,1,0,0,0})->mask==Head);
    for(const char* name:{"seat","heal","radio","death","swim","ladder","vault","parachute",
        "revive","injured","tool","sprint","prone","fire","reload","melee","supply","pilot"}) {
        char row[128]; std::snprintf(row,sizeof(row),"%s * * * * * * other head",name);
        assert(t.line(row) && t.resolve(name,{0,0,1,0,0,0}));
    }
    int a,b,x,y,z;
    t.bind(&a,&x,"custom"); t.bind(&b,&y,"other");
    assert(!t.target(*t.find(&x),*r));
    t.bind(&a,&z,"other");
    assert(t.target(*t.find(&x),*r)==&z);
    t.unbind(&z);
    assert(!t.target(*t.find(&x),*r));
    t.bind(&a,&z,"OtHeR");
    assert(t.target(*t.find(&x),*r)==&z);
    std::puts("5.3 custom actions, contexts, explicit fallbacks, manager isolation OK");
}

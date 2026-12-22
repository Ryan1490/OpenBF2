// [CHOSEN, not recovered] Ryan1490/OpenBF2#15. Deterministic load-time policy.
#include "../../BF2/Sound/SoundProfile.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace dice::hfe;
    using namespace soundmix;
    Profile a, b;
    assert(a.category == -1 && a.gain < 0 && a.range < 0 && a.bass < 0 && !a.role);
    a.setCategory("HeLi");
    a.setRole("Rotor");
    a.setGain("1.5");
    a.setRange("0.25");
    a.setBass("0");
    assert(a.category==Heli && a.gain==1.5f && a.range==0.25f && a.bass==0);
    assert(a.compatible(Heli) && !a.compatible(Weapon));
    assert(!b.role && b.gain<0 && b.bass<0);
    auto active=a.resolve(Other,true,Weapon,0.5f);
    assert(active.family==Weapon && active.gain==0.5f && active.range==0.25f && !active.role);
    auto restored=a.resolve(Other,true);
    assert(restored.family==Heli && restored.gain==1.5f && restored.range==0.25f && restored.role);
    assert(a.resolve(Other,false).range==1 && b.resolve(Other,true).gain==1);
    assert(a.resolve(Other,true,Explosion).sub==0);
    assert(a.resolve(Other,false,Explosion).sub<0 && restored.sub<0);
    a.setCategory("nope");
    a.setRole("gun?");
    a.setGain("NaN");
    a.setRange("0.24");
    a.setBass("1.2");
    assert(a.invalid==31 && a.gain==1.5f && a.range==0.25f && a.bass==0 && a.category==Heli);
    a.setGain("1oops");
    a.setRange("inf");
    a.setBass("-0.01");
    assert(a.invalid==31 && a.gain==1.5f && a.range==0.25f && a.bass==0);
    a.setGain("0");
    a.setRange("4");
    a.setBass("1");
    a.setRole("AUTO");
    a.setCategory("auto");
    assert(!a.invalid && !a.role && a.gain==0 && a.range==4 && a.category==-1);
    a.setGain("auto");
    assert(a.gain<0 && a.getGain()=="auto");
    assert(!packBass(-1) && unpackBass(0)==1 && unpackBass(packBass(0))==0);
    assert(unpackBass(packBass(1))==1 && unpackBass(packBass(0.5f))==0.5f);
    assert(!(packBass(1) & (ClassMask | 0x00ffffffu)));
    Shot s;
    assert(!s.role(Weapon));
    s.rpm=800; s.velocity=950; s.capacity=30; s.carried=true; s.automatic=true;
    assert(std::string(s.role(Weapon))=="assault-rifle");
    s.capacity=100;
    assert(std::string(s.role(Weapon))=="lmg");
    s.carried=false; s.rpm=3000;
    assert(std::string(s.role(Heavy))=="minigun");
    s.accelerates=true; s.explosive=true;
    assert(std::string(s.role(Launcher))=="rocket");
    s.guided=true;
    assert(std::string(s.role(Launcher))=="missile");
    assert(!s.role(Handling));
    std::puts("OK profiles: isolation, invalid values, reset, compatible roles, flags, weapon evidence");
}

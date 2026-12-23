// [CHOSEN, not recovered] #16. Standalone checks, no device or game.
#include "../../BF2/Sound/SoundEngine/Acoustics.h"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace dice::hfe::acoustics;

int main() {
    // [CHOSEN, not recovered] #16. Listener and emitter on one side of x=10.
    Survey survey;
    Point ear={0,0,0}, source={2,0,0};
    assert(!survey.first(ear,source).gain);
    survey.record(0,ear,{10,0,0},{1,0,0});
    Bounce tap=survey.first(ear,source);
    assert(tap.gain>0 && tap.gain<=0.14f && tap.image.x==18);
    assert(tap.lead(44100,1)==2057 && tap.lead(44100,0.5f)==1029);
    assert(!survey.first(ear,{15,0,0}).gain); // far side
    assert(!survey.first(ear,{2,0,50}).gain); // outside the measured patch
    assert(!survey.first({0,0,6},source).gain); // stale probe
    survey.record(4,ear,{-6,0,0},{1,0,0});
    assert(survey.first(ear,source).image.x==-14);
    survey.record(4,ear,{},{}); // no hit
    assert(survey.first(ear,source).image.x==18);
    survey.record(0,ear,{10,0,0},{0,1,0});
    assert(!survey.first(ear,source).gain); // floor
    short pulse[480]={}, filtered[480]={};
    pulse[0]=30000;
    soften(pulse,filtered,480,48000);
    assert(filtered[0]>0 && filtered[0]<pulse[0] && filtered[1]>0 && !filtered[479]);
    // AIX Dalian, tick 4045. The last, out-of-range arrival is not the shock source.
    Blast blast;
    assert(blast.raise(0.24078f,34.165f,0));
    assert(!blast.raise(0.24078f,34.170f,0.5f));
    assert(!blast.raise(0.00281f,34.165f,0.05490f));
    assert(!blast.raise(0.0f,33.432f,0.12549f));
    blast.release(1.0f/30);
    assert(blast.peak==0.24078f && blast.distance==34.165f && !blast.cover);
    assert(std::fabs(blast.level-0.22226f)<0.00001f);
    assert(!blast.raise(0.11f,3,1));
    assert(blast.raise(0.23f,7,0.5f) && blast.distance==7 && blast.cover==0.5f);
    blast.release(2);
    assert(!blast.peak && !blast.distance && !blast.cover && !blast.level);
    assert(screen(0,3,0.8f)==0 && screen(3,3,0.8f)==0.8f);
    assert(screen(1,3,0.8f)>0 && screen(1,3,0.8f)<screen(2,3,0.8f));
    assert(screen(2,3,0.8f)<screen(3,3,0.8f));
    assert(screen(1,1,0)==0);
    assert(shock(0)==1 && shock(0.8f)<shock(0.25f) && shock(1)>0);
    assert(duck(0)==1 && duck(0.8f)>shock(0.8f) && duck(1)<1);
    assert(direct(0.8f,true)>direct(0.8f,false) && direct(0,true)==1);
    assert(approach(0.4f,1,0.1f)==0.5f);
    static PathHistory history;
    Path path={1.99f,0,1,301.99f,0,0,7};
    const unsigned key=history.remember(path);
    unsigned packed=tag(key,0.5f,2);
    assert((packed&3)==2 && history.matches(packed,path,300) && !history.matches(1,path,300));
    path.x+=0.02f;
    path.a+=0.02f;
    assert(history.matches(packed,path,300)); // both ends crossed a grid line
    path.a+=25;
    assert(history.matches(packed,path,300) && !history.matches(packed,path,60));
    path.a+=64;
    assert(!history.matches(packed,path,300));
    path.a=301.99f;
    path.y+=7;
    assert(!history.matches(packed,path,300));
    path.y=0;
    ++path.view;
    assert(!history.matches(packed,path,300));
    --path.view;
    for (unsigned i=0;i<PathHistory::capacity;++i) history.remember(path);
    assert(!history.matches(packed,path,300));
    assert(sizeof(history)<40*1024);
    Path east={0,0,0,100,0,0,1}, north={0,0,0,0,0,100,1};
    auto eastTag=tag(history.remember(east,3),1,0);
    auto northTag=tag(history.remember(north),1,0);
    Changes dirty;
    dirty.add(50,4,0,1);
    history.invalidate(dirty);
    assert(!history.matches(eastTag,east,100) && history.matches(northTag,north,100));
    eastTag=tag(history.remember(east),0,1);
    dirty.add(50,0,0,1);
    history.invalidate(dirty);
    assert(!history.matches(eastTag,east,100) && history.matches(northTag,north,100));
    dirty.add(0,0,0,0);
    history.invalidate(dirty);
    assert(!history.matches(northTag,north,100));
    assert(sizeof(Changes)<64);
    assert(std::fabs(wall(packed,0.9f)-0.5f)<0.003f);
    assert(wall(0,0.65f)==0.65f && wall(tag(key,0,0),0.7f)==0);
    Room room;
    for (int i=0;i<32;++i) room.observe(0);
    assert(room.level==0 && room.enclosure()==0);
    for (int i=0;i<40;++i) room.observe(i%4==0 ? 1.0f : 0.0f);
    const float street=room.level;
    assert(street>0 && street<0.24f);
    // The pair of probes faces east and west. A source on the perpendicular
    // axis loses more reflected treble. Rotating both preserves the answer.
    const float axis=room.axis(0), diagonal=room.axis(1);
    assert(axis==1 && diagonal==0);
    assert(facadeLoss(axis,diagonal,10,0,0)==0);
    assert(facadeLoss(axis,diagonal,-10,0,0)==0);
    assert(facadeLoss(axis,diagonal,0,0,10)==300);
    assert(facadeLoss(0,1,7,0,-7)==300);
    assert(facadeLoss(0,0,1,0,2)==0 && facadeLoss(1,0,0,30,0)==0);
    assert(facadeLoss(1,0,0,0,0)==0);
    assert(!edgeGain(tag(key,0.3f,1),0.3f,1));
    const unsigned opening=tag(key,0.3f,1,true);
    assert(edgeGain(opening,0.3f,1)>0 && !edgeGain(opening,0.3f,0));
    assert(edgeGain(opening,0.3f,1)+direct(0.3f,true)<1);
    assert(wall(opening,0)==wall(tag(key,0.3f,1),0));
    for (int i=0;i<48;++i) room.observe(1);
    assert(room.level>street && room.enclosure()>0.95f);
    for (int i=0;i<100;++i) room.observe(0);
    assert(room.level==0);
    assert(directLimit(196,true,4)==192 && directLimit(196,false,4)==196);
    assert(directLimit(4,true,4)==0 && directLimit(0,false,4)==0);
    assert(layerFits(192,180,4,8));
    assert(!layerFits(192,180,5,8));
    assert(!layerFits(192,192,0,1));
    assert(!layerFits(192,191,1,1));
    assert(!layerFits(0,0,0,1));
    assert(!layerFits(192,0,0,9));
    assert(layerFits(192,180,4,6,2));
    assert(!layerFits(192,40,0,7,2));
    assert(layerFits(192,40,0,7,1));
    assert(!layerFits(192,40,0,8,1));
    Budget budget;
    assert(!budget.take());
    budget.begin();
    int count=0;
    for (int i=0;i<1000;++i) if(budget.take()) ++count;
    assert(count==4);
    std::puts("OK paths: opening, shelter, shock, duck, moving source, weather, room and 4-ray cap");
}

// [CHOSEN, not recovered] #15. Exercise the real VoiceMessages registry and radio playback.
// A recording null device counts calls and evaluates the actual gain pointers without opening audio.
#include "../../BF2/Game/GameLogic/VoiceMessages.h"
#include "../../BF2/Sound/BfSound.h"
#include "../../BF2/Sound/NullSound.h"
#include "../../BF2/Sound/SoundProfile.h"
#include "../../BF2/Sound/SoundPolicy.h"
#include "../../BF2/Game/Objects/Game/Soldier.h"
#include "../../BF2/Core/StringUtil.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>

namespace dice { namespace hfe {
IBfSound* g_bfSound = nullptr;
int BfSoundNull::release() { return 1; }
// Unrelated help, gesture and 3D soldier paths must not be used by this radio-only fixture.
std::string getLowerCase(const std::string&) { std::abort(); }
void world::Soldier::say(ISound*, int) { std::abort(); }
const char* world::Soldier::playEmote(const std::string&) { std::abort(); }
} }

using namespace dice::hfe;
namespace {
int played;
struct Recording : NullSound {
    ISoundTemplate* source = nullptr;
    ISoundEvaluator* evaluator = nullptr;
    const float* level = nullptr;
    void setVolumeEvaluator(ISoundEvaluator* e, const float* v) override { evaluator=e; level=v; }
    ISoundTemplate* getTemplate() const override { return source; }
    float gain() const { return evaluator->getValue(*level, 0); }
    int playSample(int, int) override { ++played; return 1; }
    void* getSampleInfo(int) const override { static float info[2] = {0,1}; return info; }
};
struct Model : NullSoundTemplate {
    Recording handles[4];
    int made=0, group=0;
    void setVolumeGroup(int g) override { group=g; }
    ISound* createSound() override {
        assert(made<4);
        handles[made].source=this;
        return &handles[made++];
    }
};
struct Engine : NullSoundEngine {
    Model models[6];
    int made=0;
    ISoundTemplate* createTemplate() override { assert(made<6); return &models[made++]; }
};
}

int main() {
    BfSoundNull facade;
    g_bfSound=&facade;
    for (int pass=0; pass<2; ++pass) {
        Engine engine;
        VoiceMessages m("a","b","local");
        m.setVolumes(0.7f,0.8f);
        const int report=m.addMessage("tank_spotted");
        m.addRadioVoice("v","t","tank","",0);
        const int order=m.addMessage("incominggrenade");
        m.addRadioVoice("v","g","grenade","",0);
        m.addRadioFilter("noise","f");
        assert(m.finalize(&engine));
        const radio_mix::Source a(1,2,7,1), b(1,2,9,1);
        assert(m.playRadioMessage(1,-1,0,0,a)==-1 && m.playRadioMessage(1,report,8,0,a)==-1);
#if DEDICATED
        // The dedicated path keeps the registry and its original null handles.
        soundmix::Profile p;
        p.setCategory("heavy");
        p.setGain("not-a-number");
        assert(p.category == soundmix::Heavy && p.gain < 0);
        const int voices=engine.models[1].made, filters=engine.models[0].made;
        assert(m.playRadioMessage(1,report,0,0,a)==0);
        assert(m.playRadioMessage(1,report,0,0,a)==0);
        assert(m.playRadioMessage(1,order,0,0,b)==1);
        assert(m.getSpeech(0)=="tank" && m.getSpeech(1)=="grenade");
        assert(engine.models[1].made==voices && engine.models[0].made==filters);
#else
        for (int i=0; i<engine.made; ++i) assert(engine.models[i].group==2);
        auto& mix=radio_mix::levels();
        mix=radio_mix::Mix();
        mix.repeat.set(0,radio_mix::now());
        soundpolicy::session() = soundpolicy::Session();
        played=0;
        mix.spotted.set(0,radio_mix::now());
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==2 && engine.models[1].made==1);
        assert(soundpolicy::session().update(true,true,false,false));
        mix.spotted.set(100,radio_mix::now()-100);
        played=0;
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==2);
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==2);
        assert(m.playRadioMessage(1,report,0,0,b)==0 && played==4);
        assert(m.playRadioMessage(1,order,0,0,a)==1 && played==6);
        mix.spotted.set(50,radio_mix::now()-100);
        mix.repeat.set(25,radio_mix::now()-100);
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==8);
        for (int i=0; i<2; ++i) {
            Model& model=engine.models[i];
            assert(model.made==3);
            assert(model.handles[0].gain()==0.8f && model.handles[1].gain()==0.4f);
            assert(model.handles[2].gain()==0.1f);
        }
        radio_mix::setVolume(0);
        int id=m.playRadioMessage(1,report,0,0,a);
        assert(id==0 && m.getSpeech(id)=="tank" && played==8);
        assert(m.playRadioMessage(1,order,0,0,a)==1 && played==10);
        assert(soundpolicy::session().update(true,true,true,false));
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==12);
        assert(soundpolicy::session().update(true,true,true,true));
        radio_mix::setVolume(100);
        radio_mix::setRepeat(0);
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==14);
        assert(m.playRadioMessage(1,report,0,0,a)==0 && played==14);
#endif
    }
#if DEDICATED
    std::puts("OK dedicated VoiceMessages: text, null handles, no client mix, optional profile");
#else
    std::puts("OK VoiceMessages: VO parent, unchanged text and orders, filter, live gain, mute, new level");
#endif
}

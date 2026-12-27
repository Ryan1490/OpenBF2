// [CHOSEN, not recovered] Ryan1490/OpenBF2#21. Offline, no game data required.
#include "../BF2/Sound/SoundEngine/LocalAmbience.h"
#include "../BF2/Sound/SoundProfile.h"
#include "../BF2/Sound/VehicleAudioState.h"
#include <cstdio>
#include <limits>

using namespace dice::hfe;
using namespace ambience;

#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
    unsigned checks = 0;
    CHECK(control(infer("ambience/insects_1.ogg,alt/insects_2.ogg", true)) == Insects);
    CHECK(control(infer("any/crickets.ogg", true)) == Insects);
    CHECK(control(infer("any/birds.ogg", true)) == Wildlife);
    CHECK(control(infer("any/birds.ogg", false)) == Preserve);
    for (auto file : {"birds_waves.ogg","sea_birds.wav","birds.ogg,water.ogg",
                      "birds_escape.wav","birds/mix.ogg","air_wind_road.ogg","rain.ogg",
                      "battle.wav","inside.wav","waterfall.wav","machine.wav","fire.wav",""}) {
        CHECK(control(infer(file,true)) == Preserve);
    }
    soundmix::Profile profile;
    profile.setRole("INSECTS");
    CHECK(profile.compatible(soundmix::Ambience));
    CHECK(!profile.compatible(soundmix::Vehicle));
    profile.setRole("bed");
    CHECK(control(profile.getRole()) == Preserve);
    profile.setRole("auto");
    CHECK(!profile.role);
    CHECK(soundmix::unpackBass(soundmix::packBass(0.5f)) == 0.5f);
    const Point still = {}, forward = {0,0,1}, moving = {0,0,20}, wind = {0,0,-12};
    const Exposure stop = exposure(still,wind,forward,0,0,0);
    const Exposure front = exposure(moving,wind,forward,0,0,0);
    const Exposure rear = exposure(moving,wind,{0,0,-1},0,0,0);
    const Exposure high = exposure(moving,wind,forward,45,0,0);
    const Exposure shade = exposure(moving,wind,forward,0,0.5f,0);
    const Exposure cab = exposure(moving,wind,forward,0,0,1);
    CHECK(stop.motionSpeed==0 && stop.mapLevel==front.mapLevel);
    CHECK(exposure({0,0,0.2f},wind,forward,0,0,0).motionSpeed==0);
    CHECK(front.motionSpeed>rear.motionSpeed && front.mapLevel>rear.mapLevel);
    CHECK(high.mapLevel>front.mapLevel && high.motionSpeed>front.motionSpeed);
    CHECK(shade.mapLevel<front.mapLevel && shade.motionSpeed<front.motionSpeed);
    CHECK(cab.mapLevel<front.mapLevel && cab.motionSpeed<front.motionSpeed);
    CHECK(exposure(moving,{0,0,8},forward,0,0,0).motionSpeed<front.motionSpeed);
    CHECK(exposure(moving,still,forward,0,0,0).motionSpeed==20);
    CHECK(timed(Wildlife,true,100,2100,2300,1000));
    CHECK(!timed(Insects,false,100,2100,2300,1000));
    CHECK(!timed(Wildlife,true,0,2100,2300,1000));
    CHECK(!timed(Wildlife,true,100,2100,2100,1000));
    CHECK(!timed(Wildlife,true,100,109,2100,1000));
    CHECK(!timed(MapWind,true,100,2100,2300,1000));
    CHECK(!timed(Preserve,true,100,2100,2300,1000));
    CHECK(interval(0)<1 && interval(12)>1);
    Activity map;
    const Point a = {-4020,44,-1300}, b = {3998,20,3500}, next = {-3870,44,-1300};
    CHECK(map.gain(0,Wildlife,a,0) == 1);
    CHECK(!map.hear(0,Blast,a,b,1));
    CHECK(!map.hear(0,Shot,a,a,0));
    CHECK(map.hear(1,Shot,a,a,1));
    const float shot = map.gain(1,Wildlife,a,0);
    CHECK(shot < 1 && shot > 0.4f);
    CHECK(map.hear(1,Shot,a,a,1) && map.gain(1,Wildlife,a,0) == shot);
    CHECK(map.hear(6,Shot,a,a,1));
    const float burst = map.gain(6,Wildlife,a,0);
    CHECK(burst < shot && map.gain(6,Wildlife,b,0)==1);
    CHECK(map.hear(12,Blast,a,a,1));
    CHECK(map.gain(12,Wildlife,a,0) < burst);
    CHECK(map.gain(12,Wildlife,next,0)==1);
    CHECK(map.gain(12,Preserve,a,0)==1);
    CHECK(map.gain(12,MapWind,a,0)==1);
    CHECK(map.gain(12,Leaves,a,0)==1);
    CHECK(map.hear(30,Overflight,b,b,1));
    CHECK(map.gain(30,Wildlife,b,0) < shot && map.gain(30,Wildlife,b,0)>burst);
    CHECK(map.gain(500,Insects,a,0)==1 && map.gain(500,Wildlife,a,0)<1);
    CHECK(map.gain(500,Wildlife,a,0) > map.gain(500,Wildlife,a,30));
    float last = 0;
    for (unsigned frame=12; frame<1120; ++frame) {
        float gain = map.gain(frame,Wildlife,a,0);
        CHECK(gain >= last && gain <= 1);
        last = gain;
    }
    CHECK(last==1);
    CHECK(air(100,35,1,false) < air(100,35,0,false));
    CHECK(approach(1,0,1)>0 && approach(0,1,1)<1);
    CHECK(approach(0.7f,0.2f,0)==0.7f);
    for (float end : {0.0f,1.0f}) {
        float gain = 1-end;
        for (int frames=1; frames<=45; ++frames) {
            gain = approach(gain,end,1);
            CHECK(std::fabs(approach(1-end,end,frames)-gain)<0.000002f);
        }
    }
    static_assert(sizeof(Activity)<1024, "activity budget");
    for (int i=0; i<10000; ++i) {
        Point p = {i*33.0f,0,0};
        CHECK(map.hear(2000+i,Blast,p,p,1));
    }
    CHECK(map.evictions>0 && map.gain(12000,Wildlife,a,0)==1);
    map = Activity();
    CHECK(map.hear(0xfffffff0u,Blast,a,a,1) && map.gain(4,Wildlife,a,0)<1);

    vehicleaudio::DriveState drive;
    CHECK(!drive.present && !drive.speed.valid);
    drive.setDrive(true,false,true,0,-2,-0.5f,-1,0.2f);
    CHECK(drive.present && drive.reducedPrecision && drive.gear==0 && drive.material<0);
    CHECK(drive.command.value==-1 && drive.soundRpm.value==-0.5f && drive.soundInput.valid);
    CHECK(!drive.mechanicalLoad.valid && !drive.torque.valid && !drive.engineBraking.valid);
    drive.setMotion(3,0,4);
    CHECK(drive.speed.valid && drive.speed.value==5);
    drive.setDrive(true,false,false,-1,0,2,0,std::numeric_limits<float>::quiet_NaN());
    CHECK(drive.gear==-1 && drive.material==0 && drive.command.valid);
    CHECK(!drive.soundRpm.valid && !drive.soundInput.valid);
    vehicleaudio::WheelState wheel;
    wheel.observe(true,7);
    CHECK(wheel.contactObserved && wheel.material==7 && !wheel.slip.valid && !wheel.angularSpeed.valid);
    wheel.observe(false,7);
    CHECK(!wheel.contactObserved && wheel.material<0 && !wheel.compression.valid);
    std::printf("%u checks OK, activity %u bytes, isolated sectors, recovery and drive state\n",
                checks, static_cast<unsigned>(sizeof(Activity)));
    return 0;
}

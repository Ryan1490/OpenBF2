// [CHOSEN, not recovered] Ryan1490/OpenBF2#21. Read-only, client-local snapshots.
#ifndef SOUND_VEHICLEAUDIOSTATE_H
#define SOUND_VEHICLEAUDIOSTATE_H

#include <cmath>

namespace dice { namespace hfe { namespace vehicleaudio {

// A missing measurement is different from zero. No pointers survive the current tick.
struct Reading {
    float value = 0;
    bool valid = false;
    void set(float v) {
        valid = std::isfinite(v);
        value = valid ? v : 0.0f;
    }
};

struct DriveState {
    bool present = false, running = false, wrecked = false, reducedPrecision = false;
    int gear = 0;                     // Raw index, valid when present. No universal neutral index.
    int material = -1;                // Negative means unavailable.
    Reading soundRpm, command, soundInput, speed;
    Reading mechanicalLoad, torque, engineBraking; // Reserved for measured inputs from the drivetrain.

    void setMotion(float x, float y, float z) {
        speed.set(std::sqrt(x*x + y*y + z*z));
    }

    void setDrive(bool on, bool wreck, bool reduced, int rawGear, int surface,
                  float rpm, float axis, float input) {
        present = true;
        running = on;
        wrecked = wreck;
        reducedPrecision = reduced;
        gear = rawGear;
        material = surface >= 0 ? surface : -1;
        // The signed audio control may be derived from an angle. It is not revolutions/min.
        soundRpm = Reading();
        if (std::fabs(rpm) <= 1.0f) soundRpm.set(rpm);
        command.set(axis);
        soundInput.set(input);
    }
};

struct WheelState {
    bool present = false, contactObserved = false;
    int material = -1;
    Reading angularSpeed, slip, compression; // No reliable measurements on the current sound path.
    void observe(bool collision, int surface) {
        present = true;
        contactObserved = collision;
        material = collision && surface >= 0 ? surface : -1;
    }
};

} } }
#endif

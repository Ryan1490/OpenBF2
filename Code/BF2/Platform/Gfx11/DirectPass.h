// [CHOSEN, not recovered] DX11/DX12 renderer: a pass whose parameters the engine writes itself, without the setters of the effect in between.
//
// An effect keeps the value of every parameter, and at the draw copies those that have changed into the constants of the two shaders. The plan of a pass
// (Gfx/Metal/EffectPlan.inc) knows where each number of a parameter goes. Whoever sets the same parameters for every draw, as the materials of the
// engine do (RendDX9/Ra/RaDirect.cpp), asks for these places once and writes there from then on. The effect no longer sends what was taken from it.
//
// Direct3D 9 has no such pass: its effects are those of D3DX.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ID3DXEffect;
struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

// Counts the writes to the blocks of all passes. Only the thread that draws writes them.
extern uint64_t g_directWrites;

class DirectPass {
public:
    enum Way {
        ByEffect,       // the effect has to know the value: a state computed from it, a preshader, a type that is converted, a value shared between effects
        Constants,      // `numbers` tells where each number goes
        Textures,       // `places` are the texture stages
        States,         // `places` are the render states that are this value and nothing else
        Unused          // nothing reads it in this pass
    };
    struct Number { uint8_t shader; uint32_t to, from; };   // shader: 0 vertex, 1 pixel; to: byte in its constants; from: number of the value, in the order of SetValue
    // The constants of a shader. Good until the pass ends.
    struct Block {
        uint8_t* bytes = nullptr;
        uint32_t size = 0;
        uint64_t* written = nullptr;
        void changed() const { *written = (uint64_t(1) << 63) | ++g_directWrites; }     // a number no write of an effect has (bf2d9::nextSerial)
    };
    Block block[2];
    std::shared_ptr<void> user;     // what the engine made for this pass; it goes with the effect

    virtual ~DirectPass() = default;
    virtual Way ask(const char* parameter, std::vector<Number>& numbers, std::vector<unsigned long>& places) = 0;
    virtual void take(const char* parameter) = 0;
    // BF2_DX_DIRECTCHECK=1. The parameters have also been given to the effect: whether all that was taken from it stands where the effect would have put it.
    struct Seen { IDirect3DBaseTexture9* (*texture)(unsigned long stage); unsigned long (*state)(unsigned long state); };
    virtual bool agrees(const Seen& seen, std::string& what) = 0;
};

// The pass that is open in `effect`, or null when its parameters have to go through the effect: not the renderer of this layer, a technique of several passes, a pass
// without a plan, BF2_DX_NODIRECT=1.
DirectPass* directPass(ID3DXEffect* effect);

} // namespace bf2gfx11

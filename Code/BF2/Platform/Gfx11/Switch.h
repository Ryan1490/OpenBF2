// [CHOSEN, not recovered] DX11/DX12 renderer: the start-up choice between Direct3D 9 and the layer over bf2rhi.
// Set the environment variable BF2_GFX_DX11=1 before the game starts to use D3D11, or BF2_GFX_DX12=1 for D3D12
// (which wins when both are set).
#pragma once
#include <string>

struct IDirect3D9;
struct IDirect3DDevice9;
struct IDirect3DPixelShader9;
struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

// True when the layer renders (D3D11 or D3D12).
bool active();
// "dx9" (the real Direct3D 9 path), "dx11" or "dx12": the renderer chosen at start. Names the shader cache folders.
const char* rendererName();
// [CHOSEN, not recovered] "d3d9", "dx11" or "dx12": the one that draws, which is another where the card cannot do the chosen one.
const char* rendererInUse();
void setRendererInUse(const char* name);
// [CHOSEN, not recovered] The folder of the mod ("mods/bf2"), before CreateDevice: each mod has its own file of pipelines in the shader cache folder.
void setMod(const std::string& folder);
// That file (bf2rhi::PipelineCache::open), empty without a shader cache folder.
std::string pipelineArchive();
// [CHOSEN, not recovered] Where the profile of the player keeps the compiled shaders of this mod, before createDirect3D. Without it they lie beside the executable.
void setCacheFolder(const std::string& folder);
// [CHOSEN, not recovered] Empties that folder, and the archive of pipelines but for those of this session.
void forgetShaders();
// Direct3DCreate9 of the chosen renderer.
IDirect3D9* createDirect3D(unsigned sdkVersion, bool reversedDepth);
// [CHOSEN, not recovered] For the calling thread: D3DXCreateEffectCompiler also makes the shaders that the first draw of each pass would ask for
// (the pixel shader linked to its vertex shader, alpha test, fog and shadow maps) and puts them in the shader cache. For threads that compile
// effects ahead; without it the game stops for a tenth of a second at each new pass, the first time a map is played.
void linkPassesToo(bool on);
// [CHOSEN, not recovered] CreatePixelShader for a shader that is no part of an effect: the layer takes no Direct3D 9 byte code. `text` is HLSL with the
// entry point "main", `profile` the Direct3D 9 one ("ps_2_0"). False when it does not compile.
bool createPixelShader(IDirect3DDevice9* device, const char* text, const char* profile, IDirect3DPixelShader9** out);

// [CHOSEN, not recovered] Nobody will open this texture again: the layer drops what was written to it once the card has it, instead of holding it twice.
// Before the texture is filled. Opening it stays possible, and slow. BF2_DX_KEEPCOPIES=1 keeps them all.
void keepNoCopy(IDirect3DBaseTexture9* texture);

// [TEMP] BF2_DX_DRAWSTATS=1: the engine names the kind of draw (the current QueueProfiler title) for the draw counter of the layer. Null = none. Thread local.
void setDrawLabel(const char* label);

} // namespace bf2gfx11

// [CHOSEN, not recovered] Drawing contexts (M12c, openbf2.mt.drawContexts). The engine plays one recorded list on a worker thread into its own
// context of the layer; the owner device joins it, in order, before anything it records later.
struct IDirect3DDevice9;
namespace bf2gfx11 {

// The context this thread records into (see contextBind), else `owner`. For code that holds a device pointer made on another thread.
IDirect3DDevice9* contextDevice(IDirect3DDevice9* owner);
// Owner (draw) thread: opens the context of `slot`; it starts from the owner's state. Null when the layer is off or the owner has recorded commands
// already: then the caller plays the list on its own thread, as before. sealOwner: a list that plays in the middle of the owner's draws (the world pass) -
// the layer sends what the owner has recorded so far to the submit thread first, so the context comes after it (this joins the contexts that are still open).
// ordered (openbf2.mt.drawContexts 3): the context reserves its place in the owner's job queue when it opens, so the seal does not wait for the contexts that are still recording; the submit thread waits at that place until the recording ends.
void* contextOpen(IDirect3DDevice9* owner, unsigned slot, bool sealOwner, bool ordered = false);
// Worker thread: records into the context until contextClose; `effectStateManager` is the engine StateManager made for the context (effects use it
// instead of the one they were created with). Close ends the recording (it becomes a job for the owner).
void contextBind(void* handle, void* effectStateManager);
unsigned contextClose(void* handle);   // returns the number of draw packets the context recorded
IDirect3DDevice9* contextDeviceOf(void* handle);
// Owner thread, outside every lock: waits for the open contexts and queues their jobs ahead of the owner's next ones. Present and Reset do it too.
void contextJoin(IDirect3DDevice9* owner);

} // namespace bf2gfx11

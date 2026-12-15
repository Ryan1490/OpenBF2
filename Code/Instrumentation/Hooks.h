// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
#pragma once
#ifdef OPENBF2_INSTRUMENTATION
namespace obf2diag {
void emit(unsigned kind, float value = 0, unsigned flags = 0) noexcept;
// [CHOSEN, not recovered] Render-thread only, one sample every 200 ms.
struct Visibility {
    float data[16];
    char name[32];
};
bool beginView() noexcept;
bool enabled() noexcept;
// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Ordered as in Monitor.ArmorEvents.
enum ArmorEvent { BeforeWreck, AfterWreck, WreckStep, RemoveRequest, SelectGroup,
    CreateFailed, Started, StopRequest, Blocked, DuplicateGroup, Suppressed, NoGroup,
    BeforeMessage, AfterMessage, Created, NoTable, HealthChange };
bool armorEnabled() noexcept;
void functionalDamage(unsigned owner,int system,const Visibility& sample) noexcept;
void armor(unsigned owner, ArmorEvent event, const Visibility& sample) noexcept;
bool controlEnabled() noexcept;
bool terrainEnabled() noexcept;
bool botsDue() noexcept;
void bot(int player, int team, bool alive, unsigned object, const char* name, const float* xyz) noexcept;
extern "C" __declspec(dllexport) void OpenBF2MonitorBehaviour(int player, int index) noexcept;
bool sampling() noexcept;
void control(unsigned id, const char* name, const float* xyz) noexcept;
void terrain(unsigned batches) noexcept;
void spatial(bool collision, unsigned binary, unsigned total, unsigned outside, bool bypass) noexcept;
void beginSelection(bool collision) noexcept;
void rejected(unsigned id, unsigned reason) noexcept;
bool selecting() noexcept;
// [CHOSEN, not recovered] Local sampled QuadTree diagnostics. No engine handles.
constexpr unsigned watchLimit=16;
enum QuadState { Missing, NoHandle, OtherTree, Unvisited, Pruned, Filtered, Hidden, Selected, Duplicate };
bool quadEnabled() noexcept;
unsigned watched(unsigned* ids) noexcept;
void quadRecord(unsigned kind, unsigned id, Visibility sample) noexcept;
void camera(const float* matrix, float fov, const float* controlled) noexcept;
void renderRange(float farPlane, float setting) noexcept;
void grid(bool collision, float x, float y, float z, float farPlane, unsigned candidates) noexcept;
bool tracingGrid() noexcept;
enum Decision { Accepted, FadeZero, Disabled, Predicate, NoGeometry, Outside };
void vehicle(unsigned id, const char* name, float x, float y, float z,
             Decision result, float fade=0, float radius=0, float thresholdSq=0) noexcept;
void endView() noexcept;
}
#define OBF2_FRAME(ok) do { if (ok) ::obf2diag::emit(1); } while (0)
#define OBF2_HEALTH(h,b,k) ::obf2diag::emit(2,h,unsigned(b) | (unsigned(k)<<1))
#define OBF2_HIT(s) ::obf2diag::emit(3,0,unsigned(s))
#define OBF2_SPAWN() ::obf2diag::emit(4)
#define OBF2_DEATH() ::obf2diag::emit(5)
#else
#define OBF2_FRAME(ok) ((void)0)
#define OBF2_HEALTH(h,b,k) ((void)0)
#define OBF2_HIT(s) ((void)0)
#define OBF2_SPAWN() ((void)0)
#define OBF2_DEATH() ((void)0)
#endif

// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
#include "Hooks.h"
#include "Motion.h"
#include <atomic>
#include "HudWatch.h"
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#include <cwchar>
#include <cstddef>

namespace obf2diag {
namespace {
constexpr unsigned capacity = 8192;
struct Sample {
    volatile LONG64 stamp;
    LONG64 ticks;
    unsigned frame, kind;
    float value;
    unsigned flags;
    Visibility visibility;
};
struct Channel {
    unsigned magic, version, slots, mask;
    volatile LONG64 published, busyDrops;
    Sample records[capacity];
};
static_assert(sizeof(Sample) == 128 && offsetof(Sample, visibility) == 32 &&
              offsetof(Channel, records) == 32, "monitor wire layout");

struct Writer {
    Channel* page = nullptr;
    unsigned mask = 0, number = 0;
    LONG64 sequence = 0;
    volatile LONG busy = 0;
    float previousHealth = 0;
    unsigned previousFlags = ~0u;
    int previousHit = -1;

    Writer() noexcept
    {
        wchar_t key[96] = {};
        const DWORD length = GetEnvironmentVariableW(L"OBF2_MONITOR", key, 96);
        constexpr wchar_t prefix[] = L"Local\\OpenBF2Monitor-";
        if (!length || length >= 96 || std::wcsncmp(key, prefix, _countof(prefix)-1)) return;
        HANDLE mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, key);
        if (!mapping) return;
        auto* p = static_cast<Channel*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Channel)));
        CloseHandle(mapping);
        if (!p) return;
        if (p->magic != 0x314d424f || p->version != 3 || p->slots != capacity) {
            UnmapViewOfFile(p);
            return;
        }
        page = p;
        mask = p->mask & 2047u;
    }
    ~Writer() { if (page) UnmapViewOfFile(page); }
};
Writer w;
}

// Bounded, non-waiting publication. Only the producer computes ring indices.
static void publish(unsigned kind, float value, unsigned flags, const Visibility* detail) noexcept
{
    if (!w.mask || (!detail && kind != 1 && !(w.mask & 2))) return;
    if (InterlockedCompareExchange(&w.busy, 1, 0)) {
        InterlockedIncrement64(&w.page->busyDrops);
        return;
    }
    bool send = true;
    switch (kind) {
    case 1: ++w.number; send = (w.mask & 1) != 0; break;
    case 2:
        send = value != w.previousHealth || flags != w.previousFlags;
        w.previousHealth = value;
        w.previousFlags = flags;
        break;
    case 3: send = w.previousHit != int(flags); w.previousHit = int(flags); break;
    case 4: w.previousFlags = ~0u; w.previousHit = -1; break;
    }
    if (send) {
        const LONG64 id = ++w.sequence;
        Sample& s = w.page->records[(id - 1) % capacity];
        InterlockedExchange64(&s.stamp, -id);
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        s.ticks = now.QuadPart;
        s.frame = w.number + (detail && kind<27 ? 1u : 0u);
        s.kind = kind;
        s.value = value;
        s.flags = flags;
        if (detail) std::memcpy(&s.visibility,detail,sizeof(s.visibility));
        InterlockedExchange64(&s.stamp, id);
        InterlockedExchange64(&w.page->published, id);
    }
    InterlockedExchange(&w.busy, 0);
}

bool armorEnabled() noexcept { return (w.mask & 1024u)!=0; }
// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only keep IDs and ticks.
namespace {
std::atomic<unsigned long long> recent[256]={};
}
bool motionDue(unsigned owner, unsigned tick) noexcept
{
    const auto tag=recent[owner%256].load(std::memory_order_relaxed);
    return armorEnabled() && tag && (tag>>32)==owner &&
           tick-static_cast<unsigned>(tag)<=3u;
}
void functionalDamage(unsigned owner,int system,const Visibility& sample) noexcept
{
    if (armorEnabled()) publish(33,static_cast<float>(system),owner,&sample);
}
void motion(unsigned owner, MotionPhase phase, const Visibility& data) noexcept
{
    if (armorEnabled()) publish(32,static_cast<float>(phase),owner,&data);
}
void armor(unsigned owner, ArmorEvent event, const Visibility& sample) noexcept
{
    if (!armorEnabled()) return;
    if (event==BeforeWreck)
        recent[owner%256].store((static_cast<unsigned long long>(owner)<<32) |
            static_cast<unsigned>(sample.data[15]),std::memory_order_relaxed);
    publish(31,static_cast<float>(event),owner,&sample);
}

void emit(unsigned kind, float value, unsigned flags) noexcept { publish(kind,value,flags,nullptr); }

// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. No pointer to a HUD value survives a call.
namespace {
struct Selection {
    char name[64];
    int id;
    unsigned type, previous;
    bool seen;
};
struct Registry {
    const void* owner;
    size_t count;
    LONG64 next, interval;
    bool changes;
    Selection slots[16];
};
Registry registry{};

bool validKey(const std::string& key) {
    if (key.empty() || key.size()>63) return false;
    for (char c : key)
        if (!(c>='a' && c<='z') && !(c>='A' && c<='Z') &&
            !(c>='0' && c<='9') && c!='_' && c!='.') return false;
    return true;
}
void describe(const char* key, int id, unsigned type) {
    Visibility payload{};
    std::memcpy(&payload, key, std::strlen(key));
    publish(27,0,type,&payload);
    for (auto& s : registry.slots)
        if (!std::strcmp(s.name,key)) { s.id=id; s.type=type; }
}
void configure(const void* owner, size_t count) {
    registry = {};
    registry.owner=owner;
    registry.count=count;
    char config[1100]{};
    const DWORD n=GetEnvironmentVariableA("OBF2_HUD_WATCH",config,sizeof(config));
    if (!n || n>=sizeof(config)) return;
    char* context=nullptr;
    auto* token=strtok_s(config,",",&context);
    if (!token) return;
    const auto hz=std::strtoul(token,nullptr,10);
    if (!hz || hz>120) return;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    registry.interval=(frequency.QuadPart+hz-1)/hz;
    token=strtok_s(nullptr,",",&context);
    if (!token) return;
    registry.changes=*token=='1';
    for (auto& s : registry.slots) {
        token=strtok_s(nullptr,",",&context);
        if (!token) break;
        if (std::strlen(token)<sizeof(s.name)) strcpy_s(s.name,token);
    }
}
}
void forgetHud(const void* owner) noexcept {
    if (registry.owner==owner) registry={};
}
void watchHud(const void* owner, const std::map<std::string,int>& names,
              const std::map<int,bool*>& booleans, const std::map<int,int*>& integers,
              const std::map<int,float*>& floats, float (*bearing)(void*), void* player) noexcept {
    if (!(w.mask & 512)) return;
    if (registry.owner!=owner || registry.count!=names.size()) {
        configure(owner,names.size());
        for (const auto& pair:names) {
            if (!validKey(pair.first)) continue;
            const int id=pair.second;
            const unsigned type=booleans.count(id)?1:integers.count(id)?2:floats.count(id)?3:0;
            if (type) describe(pair.first.c_str(),id,type);
        }
        if (bearing) describe("player.hitFromDirection",-1,3);
    }
    if (!registry.slots[0].name[0]) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (now.QuadPart<registry.next) return;
    registry.next=now.QuadPart+registry.interval;
    for (auto& s:registry.slots) {
        if (!s.type) continue;
        unsigned bits=0;
        float value=0;
        if (s.type==1) {
            auto it=booleans.find(s.id);
            if (it==booleans.end() || !it->second) continue;
            bits=*it->second?1:0;
        } else if (s.type==2) {
            auto it=integers.find(s.id);
            if (it==integers.end() || !it->second) continue;
            bits=static_cast<unsigned>(*it->second);
        } else {
            if (s.id==-1) {
                if (!player || !bearing) continue;
                value=bearing(player);
            } else {
                auto it=floats.find(s.id);
                if (it==floats.end() || !it->second) continue;
                value=*it->second;
            }
            if (!std::isfinite(value)) continue;
            std::memcpy(&bits,&value,sizeof(bits));
        }
        if (registry.changes && s.seen && bits==s.previous) continue;
        Visibility payload{};
        std::memcpy(&payload,s.name,sizeof(s.name));
        publish(27+s.type,value,bits,&payload);
        s.previous=bits;
        s.seen=true;
    }
}

namespace {
struct Trace {
    LONG64 next;
    bool active;
    unsigned pass, count, omitted;
    bool selecting, collision;
    unsigned rejects;
    unsigned quadPass;
    bool inSelection;
    Visibility view, query;
};
thread_local Trace trace{};
}

bool enabled() noexcept { return (w.mask & (4|8|16|128|256))!=0; }
namespace {
struct Watch { unsigned id; ULONGLONG until; float distanceSq; char name[32]; };
thread_local Watch targets[watchLimit]{};
void remember(unsigned id,const char* name,float x,float y,float z) noexcept
{
    const auto& d=trace.query.data;
    x-=d[0]; y-=d[1]; z-=d[2];
    const float distance=x*x+y*y+z*z;
    if (!(distance<=250.f*250.f)) return;
    const auto now=GetTickCount64();
    Watch* slot=nullptr;
    for (auto& item:targets) {
        if (item.id==id && item.until>now) { slot=&item; break; }
        if (item.until<=now || (!slot && item.distanceSq>distance) ||
            (slot && slot->until>now && item.distanceSq>slot->distanceSq)) slot=&item;
    }
    if (!slot) return;
    *slot={};
    slot->id=id;
    slot->until=now+15000;
    slot->distanceSq=distance;
    for (unsigned i=0;i<sizeof(slot->name)-1 && name[i];++i) slot->name[i]=name[i];
}
}

bool quadEnabled() noexcept { return trace.inSelection && trace.quadPass && trace.quadPass<=8; }
unsigned watched(unsigned* ids) noexcept
{
    unsigned count=0;
    const auto now=GetTickCount64();
    for (auto& item:targets) if (item.until>now) ids[count++]=item.id;
    return count;
}
void quadRecord(unsigned kind,unsigned id,Visibility v) noexcept
{
    if (!quadEnabled()) return;
    v.data[0]=float(trace.quadPass);
    v.data[1]=trace.collision ? 1.f : 0.f;
    if (kind==25) for (auto& item:targets) if (item.id==id && item.until) {
        for(unsigned i=0;i<sizeof(item.name);++i) v.name[i]=item.name[i];
        break;
    }
    publish(kind,0,id,&v);
}
extern "C" __declspec(dllexport) bool OpenBF2MonitorWantsBehaviour() noexcept { return (w.mask & 64)!=0; }
bool controlEnabled() noexcept { return (w.mask & 8)!=0; }
bool terrainEnabled() noexcept { return (w.mask & 16)!=0; }
bool sampling() noexcept { return trace.active; }

namespace {
alignas(8) volatile LONG64 behaviours[256]={};
}

// Instrumented local AI module only. Exchange scalar values, never object pointers.
extern "C" __declspec(dllexport) void OpenBF2MonitorBehaviour(int player, int index) noexcept
{
    if (!(w.mask & 64) || unsigned(player)>=256 || index< -1 || index>255) return;
    const LONG64 stamp=static_cast<LONG64>(GetTickCount64())*512+index+2;
    InterlockedExchange64(&behaviours[player],stamp);
}

bool botsDue() noexcept
{
    static thread_local ULONGLONG next;
    if (!(w.mask & 32)) return false;
    const auto now=GetTickCount64();
    if (now<next) return false;
    next=now+500;
    return true;
}

void bot(int player, int team, bool alive, unsigned object, const char* name, const float* xyz) noexcept
{
    if (!(w.mask & 32)) return;
    Visibility v{};
    v.data[0]=float(team);
    v.data[1]=alive ? 1.f : 0.f;
    v.data[2]=xyz ? 1.f : 0.f;
    v.data[6]=-2; // unavailable, distinct from -1 (no active behaviour)
    if (xyz) {
        for(int i=0;i<3;++i) v.data[3+i]=xyz[i];
        for(unsigned i=0;i<sizeof(v.name)-1 && name[i];++i) v.name[i]=name[i];
    }
    if ((w.mask & 64) && unsigned(player)<256) {
        const auto stamp=InterlockedCompareExchange64(&behaviours[player],0,0);
        const auto age=GetTickCount64()-stamp/512;
        if (alive && stamp && age<=1000) {
            v.data[6]=float(int(stamp%512)-2);
            v.data[7]=float(age);
        } else if (!alive && stamp) {
            InterlockedCompareExchange64(&behaviours[player],0,stamp);
        }
    }
    publish(22,float(player),object,&v);
}

// Keep transitions between the slower spatial samples. Never store game pointers.
void control(unsigned id, const char* name, const float* xyz) noexcept
{
    static thread_local unsigned previous;
    static thread_local bool seen, present;
    if (!controlEnabled()) return;
    const bool changed = !seen || previous!=id || present!=(xyz!=nullptr);
    if (changed && (w.mask & 256) && !sampling()) trace.next=0;
    if (!changed && !sampling()) return;
    seen = true;
    previous = id;
    present = xyz!=nullptr;
    Visibility v{};
    v.data[0] = present ? 1.f : 0.f;
    if (present) {
        for (int i=0; i<3; ++i) v.data[1+i]=xyz[i];
        for (unsigned i=0; i<sizeof(v.name)-1 && name[i]; ++i) v.name[i]=name[i];
    }
    publish(18,changed ? 1.f : 0.f,id,&v);
}

void terrain(unsigned batches) noexcept
{
    if (sampling() && terrainEnabled()) publish(20,0,batches,&trace.view);
}

void beginSelection(bool collision) noexcept
{
    trace.inSelection=sampling() && (w.mask & 256);
    if (trace.inSelection) ++trace.quadPass;
    trace.selecting = (w.mask & 4) && sampling() && trace.pass<8;
    trace.collision = collision;
}

bool selecting() noexcept { return trace.selecting; }

void rejected(unsigned id, unsigned reason) noexcept
{
    if (!selecting()) return;
    if (++trace.rejects>64) { ++trace.omitted; return; }
    Visibility v{};
    v.data[0]=float(trace.pass+1);
    v.data[1]=trace.collision ? 1.f : 0.f;
    publish(21,float(reason),id,&v);
}

void spatial(bool collision, unsigned binary, unsigned total, unsigned outside, bool bypass) noexcept
{
    trace.selecting=false;
    trace.inSelection=false;
    if (!(w.mask & (4|256)) || !sampling()) return;
    if (trace.pass>=8) { if (bypass) ++trace.omitted; return; }
    Visibility v{};
    v.data[0]=float(trace.pass+1);
    v.data[1]=collision ? 1.f : 0.f;
    v.data[2]=float(binary);
    v.data[3]=float(total-binary);
    v.data[4]=float(outside);
    v.data[5]=bypass ? 1.f : 0.f;
    if (w.mask & 4) publish(19,0,total,&v);
    if (bypass) ++trace.pass;
}

bool beginView() noexcept
{
    if (!enabled()) return false;
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    if (now.QuadPart < trace.next) return false;
    QueryPerformanceFrequency(&frequency);
    trace = {};
    trace.next = now.QuadPart + frequency.QuadPart / 5;
    trace.active = true;
    return true;
}

void camera(const float* matrix, float fov, const float* controlled) noexcept
{
    auto& d = trace.view.data;
    for (int i=0; i<3; ++i) {
        d[i] = matrix[12+i];
        d[3+i] = controlled ? controlled[i] : 0;
        d[12+i] = matrix[8+i];
    }
    d[7] = fov;
    d[10] = controlled ? 1.f : 0.f;
    d[15] = 1;
}

void renderRange(float farPlane, float setting) noexcept
{
    if (!trace.active) return;
    trace.view.data[6] = farPlane;
    trace.view.data[8] = setting;
    if (w.mask & 128) publish(14,0,0,&trace.view);
}

void grid(bool collision, float x, float y, float z, float farPlane, unsigned candidates) noexcept
{
    if (!trace.active) return;
    if (!(w.mask & (4|256))) return;
    if (++trace.pass > 8) { ++trace.omitted; return; }
    trace.query = {};
    auto& d = trace.query.data;
    d[0]=x; d[1]=y; d[2]=z; d[6]=farPlane;
    d[9]=float(trace.pass); d[10]=collision ? 1.f : 0.f;
    if (w.mask & 4) publish(15,0,candidates,&trace.query);
}

bool tracingGrid() noexcept { return trace.active && trace.pass && trace.pass<=8; }

void vehicle(unsigned id, const char* name, float x, float y, float z,
             Decision result, float fade, float radius, float thresholdSq) noexcept
{
    if (!tracingGrid()) return;
    if ((w.mask & 256) && result==Accepted) remember(id,name,x,y,z);
    if (!(w.mask & 4)) return;
    if (++trace.count > 64) { ++trace.omitted; return; }
    Visibility v = trace.query;
    v.data[3]=x; v.data[4]=y; v.data[5]=z;
    v.data[7]=fade; v.data[8]=radius; v.data[11]=thresholdSq;
    for (unsigned i=0; i<sizeof(v.name)-1 && name[i]; ++i) v.name[i]=name[i];
    publish(16,float(result),id,&v);
}

void endView() noexcept
{
    if (!trace.active) return;
    trace.active = false;
    if (trace.omitted) publish(17,0,trace.omitted,&trace.view);
}
}

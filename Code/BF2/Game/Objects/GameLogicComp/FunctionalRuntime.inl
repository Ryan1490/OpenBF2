// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Included in ArmorGLComp.cpp.
// The server runs the rules and publishes each vehicle's state. A client only applies what it
// receives, so a repeated or missed local hit can never make it disagree with the server.
#include "FunctionalDamage.h"
#include "../../../Sound/BfSound.h"
#include "../../../Sound/ObjectSoundNode.h"
#include "FunctionalAudio.inl"
#include "../../Common/OpenBF2Channel.h"
#include "../../../Core/ContentError.h"
#include "../../../IO/Network/INetworkable.h"
#include "../../../Physics/Material.h"
#include "../../../Physics/MaterialManager.h"
#include <mutex>
#include <atomic>
#include <random>
namespace dice { namespace hfe { namespace world {
extern IBase* materialManager;   // Core/Globals.cpp
namespace functional {
static thread_local const void* regenerating=nullptr;
static thread_local Strike* currentStrike=nullptr;

// ---- Read by the bots, whose thread must not touch the registry.
struct Mobility { float value,remaining,control,condition; };
static std::mutex aiLock;
static std::atomic<bool> anyMobility{false},anyDown{false};
static std::unordered_map<unsigned,Mobility> mobility;
static std::unordered_map<const IObject*,std::vector<std::string>> down;   // root -> weapons out of order
#if defined(_WIN32)
extern "C" __declspec(dllexport)
#else
extern "C" __attribute__((visibility("default"),used))
#endif
float bf2FunctionalMobility(int id,float* remaining,float* control) {
    if (!anyMobility.load(std::memory_order_relaxed)) return -1;
    std::lock_guard<std::mutex> guard(aiLock);
    const auto it=mobility.find(static_cast<unsigned>(id));
    if (it==mobility.end() || (it->second.value<0 && it->second.control==1)) return -1;
    if (remaining) *remaining=it->second.remaining;
    if (control) *control=it->second.control;
    return it->second.value;
}
// 1 when a wrench finds nothing to do on that vehicle but its health (Runtime::condition).
#if defined(_WIN32)
extern "C" __declspec(dllexport)
#else
extern "C" __attribute__((visibility("default"),used))
#endif
float bf2FunctionalCondition(int id) {
    if (!anyMobility.load(std::memory_order_relaxed)) return 1;
    std::lock_guard<std::mutex> guard(aiLock);
    const auto it=mobility.find(static_cast<unsigned>(id));
    return it==mobility.end()?1:it->second.condition;
}
bool weaponDown(IObject* weapon) {
    if (!anyDown.load(std::memory_order_relaxed) || !weapon || !weapon->getTemplate()) return false;
    const IObject* const root=getRootParent(weapon);
    std::lock_guard<std::mutex> guard(aiLock);
    const auto it=down.find(root);
    return it!=down.end() && contains(it->second,weapon->getTemplate()->getName());
}
static void listWeapons(IObject* owner,const Profile* p,const Runtime* r) {
    std::vector<std::string> names;
    if (p && r) for (std::size_t i=0;i<r->parts.size() && i<p->parts.size();++i)
        if (r->parts[i].broken) names.insert(names.end(),p->parts[i].weapons.begin(),p->parts[i].weapons.end());
    if (names.empty() && !anyDown.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> guard(aiLock);
    if (names.empty()) down.erase(owner); else down[owner].swap(names);
    anyDown.store(!down.empty(),std::memory_order_relaxed);
}

// ---- Queries of the simulation and the HUD.
static Runtime* lookup(IObject* object) {
    auto& live=db().live;
    if (live.empty() || !object) return nullptr;
    auto it=live.find(getRootParent(object));
    return it==live.end()?nullptr:&it->second;
}
static const std::string& nameOf(IObject* object) {
    static const std::string none;
    return object && object->getTemplate()?object->getTemplate()->getName():none;
}
EngineFeedback feedback(IObject* engine) {
    Runtime* r=lookup(engine);
    if (!r) return {};
    const Profile& p=*r->profile;
    if (!r->governs(p,nameOf(engine))) return {};
    EngineFeedback result={p.engineSound,p.engineEffects,factor(engine,Motor),r->stalled(p,nameOf(engine))};
    if (r->cranking && p.sounds)
        for (const Alert& alert:p.alerts)
            if (alert.source==Motor && alert.event==StarterEvent && (alert.outside || localCrew(getRootParent(engine)))) {
                result.starter=alert.sample;
                result.placed=alert.half>0;
            }
    return result;
}
// The driver's request, which survives a failure. A vehicle without an engine object has nobody to wait for.
static void countRequests(IObject* object,int& engines,int& requested) {
    for (;object;object=object->getSibling()) {
        if (object->getTemplate() && object->getTemplate()->getClassID()==CID_EngineTemplate) {
            ++engines;
            if (static_cast<EngineBase*>(object)->requested()) ++requested;
        }
        countRequests(object->getChild(),engines,requested);
    }
}
static bool manned(IObject* owner,const Profile& p,const Runtime& r) {
    if (!(p.restartDelay>0) || r.stages[Motor]!=3) return true;
    int engines=0,requested=0;
    countRequests(owner->getChild(),engines,requested);
    return !engines || requested;
}
static void countEngines(IObject* object,int& dead,int& alive) {
    for (;object;object=object->getSibling()) {
        if (object->getTemplate() && object->getTemplate()->getClassID()==CID_EngineTemplate)
            ++(feedback(object).stalled?dead:alive);
        countEngines(object->getChild(),dead,alive);
    }
}
float cabinTarget(IObject* seat) {
    const Runtime* const r=lookup(seat);
    if (!r || !r->profile || !r->profile->engineSound || r->stages[Motor]!=3) return 1;
    int dead=0,alive=0;
    countEngines(getRootParent(seat)->getChild(),dead,alive);
    return dead && !alive?r->profile->cabinSound:1;
}
float factor(IObject* object,int system) {
    const Runtime* r=lookup(object);
    return r?r->output(*r->profile,system,nameOf(object),static_cast<unsigned>(WorldPref::getTickCount())):1;
}
bool stopped(IObject* object,int system) {
    const Runtime* r=lookup(object);
    return r && r->stopped(*r->profile,system,nameOf(object));
}
void failedAttempt(IObject* object,int system) {
    Runtime* const r=lookup(object);
    if (r && !(system==Motor && r->cranking)) denied(getRootParent(object),*r,system);
}
void logFor(IObject* object,const std::string& text) {
    if (Runtime* r=lookup(object)) note(getRootParent(object),*r->profile,text);
}
bool refuseShot(IObject* weapon) {
    if (!weaponDown(weapon)) return false;
    if (Runtime* r=lookup(weapon)) {
        const unsigned tick=static_cast<unsigned>(WorldPref::getTickCount());
        if (int(tick-r->nextNote)>=0) {
            r->nextNote=tick+30;
            note(getRootParent(weapon),*r->profile,"shot refused: "+weapon->getTemplate()->getName());
        }
        const auto& parts=r->profile->parts;
        for (std::size_t i=0;i<parts.size() && i<r->parts.size();++i)
            if (r->parts[i].broken && contains(parts[i].weapons,weapon->getTemplate()->getName())) {
                denied(getRootParent(weapon),*r,Count+static_cast<int>(i));
                break;
            }
    }
    return true;
}
float health(IObject* object,int system) {
    Runtime* r=lookup(object);
    return r?r->hp[system]:1;
}
int stage(IObject* object,int system) {
    Runtime* r=lookup(object);
    if (!r) return 0;
    if (system>=0) return r->stages[system];
    if (r->anyBroken()) return 3;
    int worst=0;
    for (int s:r->stages) if (s>worst) worst=s;
    return worst;
}
bool starting(IObject* object) {
    const Runtime* r=lookup(object);
    return r && r->cranking;
}
bool partDown(IObject* object,int index) {
    const Runtime* r=lookup(object);
    return r && index>=0 && static_cast<std::size_t>(index)<r->parts.size() && r->parts[index].broken;
}
bool needsRepair(IObject* object) {
    const Runtime* r=lookup(object);
    return r && r->needsRepair(*r->profile);
}

// ---- Network.
static unsigned networkId(IObject* owner) {
    const io::INetworkable* const net=owner->getNetworkable();
    return net?net->m_networkableId:0;
}
static bool identify(IObject* owner,State& s) {
    if (!owner->getNetworkable() || !owner->getTemplate()) return false;
    s.object=static_cast<unsigned short>(networkId(owner));
    s.model=modelHash(owner->getTemplate()->getName());
    return true;
}
static void send(int connectionId,const State& s) {
    unsigned char wire[StateSize];
    encode(s,wire);
    openbf2_channel::serverSendFunctional(connectionId,wire,StateSize);
}
// Tells each player of ours what he may know of this vehicle and does not know yet.
static void publish(IObject* owner,const Profile& p,Runtime& r,bool news) {
    r.pending=false;
    State full=r.capture();
    if ((full.neutral() && r.book.told.empty()) || !identify(owner,full)) return;
    const std::vector<int> players=openbf2_channel::serverPeers(openbf2_channel::CAP_FUNCTIONAL);
    if (players.empty()) return;
    const Outside shown=outside(p);
    auto* const seat=static_cast<IPlayerControlObject*>(owner->queryInterface(IID_IPlayerControlObject));
    const int team=seat?seat->getTeam():0;
    const Vec3 at=owner->getAbsolutePosition();
    const unsigned tick=static_cast<unsigned>(WorldPref::getTickCount());
    for (const int id:players) {
        IPlayer* const player=playerManager?playerManager->getPlayerFromId(id):nullptr;
        IObject* const body=player?player->getVehicle():nullptr;     // his soldier, his seat, or the free camera
        Audience who=Nobody;
        if (body) {
            const Vec3& eye=body->getAbsolutePosition();
            const float x=eye.x-at.x,y=eye.y-at.y,z=eye.z-at.z;
            who=audience(getRootParent(body)==owner,x*x+y*y+z*z,p.range,r.book.known(id));
        }
        State out;
        const Book::Send answer=r.book.tell(id,who,seenFrom(full,who,shown,player && (team<=0 || player->getTeam()==team)),news,tick,out);
        if (answer==Book::Now) send(id,out);
        else if (answer==Book::Later) r.pending=true;
    }
}
// Has a player of ours just climbed in? His game foresees the motion from now on, so it needs the exact state.
static bool boarded(IObject* owner,const Runtime& r) {
    auto* const seat=static_cast<IPlayerControlObject*>(owner->queryInterface(IID_IPlayerControlObject));
    if (!seat || !seat->getPcos()) return false;
    for (const auto& entry:*seat->getPcos()) {
        IPlayer* const player=entry.second?entry.second->getOccupingPlayer():nullptr;
        if (player && !player->getIsAIPlayer() && r.book.known(player->getId())!=Crew &&
            (openbf2_channel::serverClientCapabilities(player->getId())&openbf2_channel::CAP_FUNCTIONAL)) return true;
    }
    return false;
}
// The players move while the vehicle does not change. One that has something to tell looks for them twice a
// second, and for its crew at every step.
static bool looksAround(IObject* owner,const Runtime& r) {
    if (r.shown.neutral() && r.book.told.empty()) return false;
    return (static_cast<unsigned>(WorldPref::getTickCount())+r.phase)%15==0 || boarded(owner,r);
}
void forgetPlayer(int connectionId) { for (auto& entry:db().live) entry.second.book.told.erase(connectionId); }
static void follow(IObject* owner,const void* model,float hp);
void receive(const void* payload) {
    if (!gameLogic || gameLogic->isServer()) return;
    State s;
    if (!decode(static_cast<const unsigned char*>(payload),StateSize,s)) return;
    Received& slot=db().received[s.object];
    slot.state=s;slot.applied=false;
    // A vehicle that does not exist here yet takes the state on its first armor update.
    IObject* const object=game?game->getObjectFromNetworkableId(s.object):nullptr;
    IObject* const root=object?getRootParent(object):nullptr;
    if (!root || !root->getTemplate()) return;
    const ArmorGLCompTemplate* const model=static_cast<ArmorGLCompTemplate*>(
        root->getTemplate()->getComponentFromClassID(CID_ArmorGLCompTemplate));
    IArmorGLComp* const armor=static_cast<IArmorGLComp*>(object_detail::LayoutAccess::armorComponent(root));
    if (model && armor) follow(root,model,armor->getHitPoints());
}
void forgetServer() { db().received.clear(); }
static bool serving() { return gameLogic && gameLogic->isServer(); }

static void clear(IObject* object) {
    auto& data=db();
    if (data.live.empty()) return;
    auto it=data.live.find(object);
    if (it==data.live.end()) return;
    Runtime& r=it->second;
    {
        std::lock_guard<std::mutex> guard(aiLock);
        mobility.erase(r.id);anyMobility.store(!mobility.empty(),std::memory_order_relaxed);
        down.erase(object);anyDown.store(!down.empty(),std::memory_order_relaxed);
    }
    stopPresentation(object,r);
    if (r.following) {
        const auto slot=data.received.find(r.phase);
        if (slot!=data.received.end()) slot->second.applied=false;
    } else if (serving())
        for (const auto& entry:r.book.told) {
            State s;s.object=entry.second.state.object;s.model=entry.second.state.model;s.cleared=true;
            send(entry.first,s);
        }
    data.live.erase(it);
}
void forgetModel(const void* model) {
    auto& models=db().models;
    auto it=models.find(model);
    if (it==models.end()) return;
    if (voice().profile==&it->second) silence();
    if (cabin().profile==&it->second) stopCabin();
    for (auto& entry:db().live) if (entry.second.profile==&it->second) muteAll(entry.second);
    for (auto& alert:it->second.alerts) if (alert.sample) static_cast<ISoundTemplate*>(alert.sample)->release();
    models.erase(it);
}

// Client: takes over the state the server last sent for this vehicle.
static void follow(IObject* owner,const void* model,float hp) {
    auto& data=db();
    if (data.received.empty()) return;
    if (!(hp>0)) { clear(owner);return; }
    const io::INetworkable* const net=owner->getNetworkable();
    if (!net || !owner->getTemplate() || owner->getParent()) return;
    auto slot=data.received.find(net->m_networkableId);
    if (slot==data.received.end() || slot->second.applied) return;
    const State s=slot->second.state;
    auto i=data.models.find(model);
    const bool same=s.model==modelHash(owner->getTemplate()->getName());   // else a vehicle that had this id
    const bool set=i!=data.models.end() && i->second.enabled;
    if (same && !set) reportContentError("Game/Objects/GameLogicComp/FunctionalRuntime.inl",__LINE__,
        "The server runs functional damage for "+owner->getTemplate()->getName()+", this copy of the mod does not");
    if (!same || !set) {
        data.received.erase(slot);
        return;
    }
    if (s.cleared) { clear(owner);data.received.erase(s.object);return; }
    slot->second.applied=true;
    const Profile& p=i->second;
    Runtime& r=data.live[owner];
    r.profile=&p;r.id=owner->getObjectId();r.phase=networkId(owner);
    int before[Count];
    for(int k=0;k<Count;++k) before[k]=r.stages[k];
    const unsigned broken=r.broken();
    const int starter=r.starter();
    r.restore(p,s);
    r.following=true;
    noteStart(owner,p,r,starter);
    if (broken!=r.broken()) listWeapons(owner,&p,&r);
    noteChanges(owner,p,r,before,broken);
    announce(owner,p,r,before,broken,s.baseline);
}

// ---- Server.
static void step(IObject* owner,const Profile& p,Runtime& r,float ratio,float dt,bool regen,bool fresh) {
    const bool changed=ratio!=r.previous;
    const float oldTime=r.disabledTime;
    const unsigned priorId=r.id;
    r.id=owner->getObjectId();r.phase=networkId(owner);
    const bool idChanged=!fresh && r.id!=priorId;
    int before[Count];
    for(int k=0;k<Count;++k) before[k]=r.stages[k];
    const int starter=r.starter();
    r.advance(p,ratio,dt,regen,manned(owner,p,r));
    noteStart(owner,p,r,starter);
    const unsigned now=r.broken();
    bool transition=r.shownBroken!=now;
    for(int k=0;k<Count;++k) if (before[k]!=r.stages[k]) transition=true;
    const float limit=p.wait?p.timeout:0;
    const bool due=oldTime<limit && r.disabledTime>=limit;
    const float condition=r.condition(p);
    if (p.ai && (fresh || changed || idChanged || due || transition || p.automatic || (starter!=0)!=r.ready || condition!=r.advised ||
        int(oldTime/p.interval)!=int(r.disabledTime/p.interval))) {
        const float left=p.abandon?(limit>r.disabledTime?limit-r.disabledTime:0):-1;
        const float power=r.steady(p,Motor)*r.steady(p,Transmission);
        const float turn=r.steady(p,Rotation),raise=r.steady(p,Elevation);
        const float control=turn<raise?turn:raise;
        r.advised=condition;
        std::lock_guard<std::mutex> guard(aiLock);
        if (idChanged) mobility.erase(priorId);
        if ((power<1 || control<1 || condition<1) && r.id) mobility[r.id]={power<1?power:-1.f,left,control,condition};
        else mobility.erase(r.id);
        anyMobility.store(!mobility.empty(),std::memory_order_relaxed);
    }
    if (transition) {
        if (r.shownBroken!=now) listWeapons(owner,&p,&r);
        noteChanges(owner,p,r,before,r.shownBroken);
        // Found damaged at its first update: nothing just happened. A first update caused by a hit
        // (dt 0) is a real loss and is announced.
        announce(owner,p,r,before,r.shownBroken,fresh && dt>0);
        r.shownBroken=now;
    }
    const State state=r.capture();
    const bool moved=!state.same(r.shown);
    r.shown=state;
    if (moved || r.pending || looksAround(owner,r)) publish(owner,p,r,transition && !(fresh && dt>0));
#ifdef OPENBF2_INSTRUMENTATION
    if (obf2diag::armorEnabled() && (fresh || changed || transition || due)) {
        for(int k=0;k<Count;++k) if (p.rules[k].active || ((r.whole>>k)&1) || before[k]!=r.stages[k]) {
            obf2diag::Visibility sample={};
            float* d=sample.data;
            d[0]=ratio;d[1]=r.hp[k];d[2]=static_cast<float>(before[k]);
            d[3]=static_cast<float>(r.stages[k]);d[4]=r.factor[k];d[5]=r.disabledTime;
            d[6]=static_cast<float>(WorldPref::getTickCount());d[7]=p.ai?1.f:0.f;
            d[8]=p.abandon?(limit>r.disabledTime?limit-r.disabledTime:0):-1;
            d[9]=speaking()?1.f:0.f;
            d[10]=k<static_cast<int>(r.effects.size())?static_cast<float>(r.effects[k].size()):0;
            obf2diag::functionalDamage(r.id,k,sample);
        }
    }
#endif
}
// Optional log: one line a second for a vehicle somebody drives, so that a report of odd behaviour
// comes with what the simulation did.
static IObject* childNamed(IObject* object,const std::string& name) {
    for (IObject* child=object?object->getChild():nullptr;child;child=child->getSibling()) {
        if (child->getTemplate() && sameName(name,child->getTemplate()->getName())) return child;
        if (IObject* const found=childNamed(child,name)) return found;
    }
    return nullptr;
}
static void trace(IObject* owner,const Profile& p,const Runtime& r,float ratio) {
    if (!p.log || WorldPref::getTickCount()%30) return;
    auto* const seat=static_cast<IPlayerControlObject*>(owner->queryInterface(IID_IPlayerControlObject));
    IPlayer* const driver=seat?seat->getOccupingPlayer():nullptr;
    if (!driver) return;
    const Vec3& at=owner->getAbsolutePosition();
    const Mat4& pose=owner->getAbsoluteTransformation();
    float speed=0;
    if (auto* const node=static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(owner))) {
        const Vec3 v=node->getTangentSpeed(at);
        speed=v.x*pose.m[8]+v.y*pose.m[9]+v.z*pose.m[10];
    }
    char text[256];
    std::snprintf(text,sizeof text,"driver %d%s, health %d%%, at %.0f/%.1f/%.0f, heading %.0f, up %.2f, speed %.1f",
        driver->getId(),driver->getIsAIPlayer()?" (bot)":"",int(ratio*100+.5f),at.x,at.y,at.z,
        std::atan2(pose.m[8],pose.m[10])*57.29578f,pose.m[5],speed);
    std::string line=text;
    for (IObject* child=owner->getChild();child;child=child->getSibling())
        if (child->getTemplate() && child->getTemplate()->getClassID()==CID_EngineTemplate) {
            auto* const engine=static_cast<EngineBase*>(child);
            line+=std::string(", engine ")+(engine->runningForRegeneration()?"on ":"off ")+percent(engine->drivePower());
            break;
        }
    for (int k=Rotation;k<=Elevation;++k) {
        std::string angles;                          // one per target: a gun and its sight must agree
        for (const auto& name:p.rules[k].targets)
            if (IObject* const part=childNamed(owner,name)) {
                if (part->getTemplate()->getClassID()!=CID_RotationalBundleTemplate) continue;
                const Vec3& angle=static_cast<RotationalBundle*>(part)->getCurrentRotation();
                std::snprintf(text,sizeof text,"%s%.1f",angles.empty()?"":"/",k==Rotation?angle.x:angle.y);
                angles+=text;
            }
        if (!angles.empty()) line+=std::string(", ")+systemName(k)+" "+angles+" at "+percent(r.factor[k]);
    }
    note(owner,p,line);
}
// What is hitting the vehicle right now, for the log.
std::string blow(IObject* owner) {
    const Strike* const strike=currentStrike;
    if (!strike || strike->m_root!=owner) return ", no hit";
    std::string text;
    if (!strike->m_struck) text=", explosion";
    else if (strike->m_struck->getTemplate()) text=", object "+strike->m_struck->getTemplate()->getName();
    auto* const materials=static_cast<MaterialManager*>(materialManager);
    if (strike->m_material>=0 && materials) {
        const auto& all=materials->getMaterialMap();
        const auto found=all.find(static_cast<unsigned>(strike->m_material));
        if (found!=all.end() && found->second) text+=", material "+found->second->getName();
    }
    return text;
}
static void update(IObject* owner,const void* model,float hp,float maximum,float dt,bool regen=false) {
    auto& data=db();
    if (data.models.empty() || !owner || !gameLogic) return;
    if (dt>0 && !data.live.empty()) {
        const auto known=data.live.find(owner);
        const auto own=data.models.find(model);
        if (known!=data.live.end() && own!=data.models.end() && known->second.profile==&own->second)
            sustain(owner,own->second,known->second);
    }
    if (!gameLogic->isServer()) { follow(owner,model,hp);return; }
    if (!(hp>0 && maximum>0)) {
        const auto gone=data.live.find(owner);      // not lookup(): a destroyed part is not its vehicle
        if (gone!=data.live.end() && gone->second.profile)
            note(owner,*gone->second.profile,"destroyed, health was "+percent(gone->second.previous)+blow(owner));
        clear(owner);
        return;
    }
    auto i=data.models.find(model);
    if (i==data.models.end() || !i->second.enabled) { clear(owner);return; }
    if (owner->getParent() || !owner->getTemplate() || owner->getTemplate()->getClassID()==CID_SoldierTemplate) return;
    const Profile& p=i->second;
    Runtime& r=data.live[owner];
    const bool fresh=!r.profile;
    r.profile=&p;
    const float ratio=clamp(hp/maximum);
    if (dt>0) trace(owner,p,r,ratio);
    if (!fresh && ratio==r.previous && r.id==owner->getObjectId() && !p.automatic && !r.pending &&
        !r.anyBroken() && r.factor[Motor]*r.factor[Transmission]>0) {
        if (dt>0 && looksAround(owner,r)) publish(owner,p,r,false);
        return;
    }
    step(owner,p,r,ratio,dt,regen,fresh);
}

Strike::Strike(IObject* victim,IObject* struckObject,int material)
    : m_root(victim && !db().models.empty()?getRootParent(victim):nullptr),m_struck(struckObject),
      m_material(material),m_outer(currentStrike) { currentStrike=this; }
Strike::~Strike() { currentStrike=m_outer; }

// The engine's shared random sequence stays untouched: retail results depend on it.
static float draw() {
    static std::minstd_rand sequence(std::random_device{}());
    return std::uniform_real_distribution<float>(0,1)(sequence);
}
void struck(IObject* owner,float loss) {
    const Strike* const strike=currentStrike;
    if (!strike || !owner || strike->m_root!=owner) return;
    auto it=db().live.find(owner);
    if (it==db().live.end()) return;
    Runtime& r=it->second;
    const Profile& p=*r.profile;
    IObject* const object=strike->m_struck;
    auto* const materials=static_cast<MaterialManager*>(materialManager);
    if (p.log && loss>=.5f) {                         // rifle bullets would flood it
        note(owner,p,"hit -"+std::to_string(int(loss+.5f))+blow(owner));
    }
    if (p.parts.empty() || (!p.hits && !p.bursts)) return;
    const auto matches=[&](const Part& part) {
        if (part.objects.empty() && part.materials.empty()) return true;
        if (object && object->getTemplate() && contains(part.objects,object->getTemplate()->getName())) return true;
        if (strike->m_material<0 || !materials) return false;
        for (const auto& name:part.materials) {
            const Material* const known=materials->getMaterialByName(name);
            if (!known) continue;
            const auto& all=materials->getMaterialMap();
            const auto hit=all.find(static_cast<unsigned>(strike->m_material));
            if (hit!=all.end() && hit->second==known) return true;
        }
        return false;
    };
    if (r.hit(p,loss,!object,WorldPref::getTickCount()/30.,matches,draw))
        step(owner,p,r,r.previous,0,false,false);
}
bool mendParts(IObject* owner,float share) {
    auto it=db().live.find(owner);
    if (it==db().live.end() || !it->second.mend(*it->second.profile,share)) return false;
    step(owner,*it->second.profile,it->second,it->second.previous,0,false,false);
    return true;
}
} } } }

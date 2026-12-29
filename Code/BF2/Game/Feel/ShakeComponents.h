// [CHOSEN, not recovered] docs/camera-shake.md, docs/stun.md, docs/suppression.md. The components of a template that say what is felt: CameraShakeComp of a weapon, a round or a vehicle,
// VehicleShakeComp of a vehicle, CameraResponseComp of a soldier, a vehicle or a seat; ExplosionStunComp of a round or a vehicle, DownStateComp and HitReactionComp of a soldier;
// ProjectileSuppressionComp of a round and SuppressionMeterComp of a soldier or his kit, both with the names of AndreasLauvhjell/OpenBF2CE (GPL-3.0). Data of the template alone, no component of the object. The original knows none of them, attaches nothing and leaves their lines out.
#ifndef GAME_FEEL_SHAKECOMPONENTS_H
#define GAME_FEEL_SHAKECOMPONENTS_H

#include "FeelRules.h"
#include "DeathRules.h"

#include "../Objects/IObjectTemplateComponent.h"
#include "../../IO/Console/IConsoleSaveable.h"

namespace dice {
namespace hfe {
namespace world { class IObject; class IObjectTemplate; }

namespace feel {

template<class Values, unsigned int Class, unsigned int Interface>
class ComponentOf : public world::IObjectTemplateComponent, public io::IConsoleSaveable
{
public:
    static const unsigned int kInterface = Interface;

    ComponentOf() : m_refCount(1) {}
    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getClassID() const;
    virtual unsigned int getInterfaceID();
    virtual world::IObjectComponent* createComponent();
    virtual void  objectCreated(world::IObject* object);
    virtual void  objectDestroyed(world::IObject* object);
    virtual void  setTemplate(world::IObjectTemplate*);
    virtual void* queryImplementation(unsigned int cid);
    virtual bool  makeScript(io::IStream* stream);

    Values values;

protected:
    virtual ~ComponentOf() {}

private:
    int m_refCount;
};

// The numbers stand in no other project's table that is known (docs/camera-shake.md).
typedef ComponentOf<Blow, 61341u, 61342u>     CameraShakeCompTemplate;
typedef ComponentOf<Rumble, 61343u, 61344u>   VehicleShakeCompTemplate;
typedef ComponentOf<Response, 61345u, 61346u> CameraResponseCompTemplate;
typedef ComponentOf<Stun, 61347u, 61348u>     ExplosionStunCompTemplate;
typedef ComponentOf<Down, 61349u, 61350u>     DownStateCompTemplate;
typedef ComponentOf<Flinch, 61351u, 61352u>   HitReactionCompTemplate;
typedef ComponentOf<Fall, 61353u, 61354u>     DeathCameraCompTemplate;
typedef ComponentOf<Presses, 61301u, 61302u>  ProjectileSuppressionCompTemplate;       // those of BF2CE
typedef ComponentOf<Meter, 61303u, 61304u>    SuppressionMeterCompTemplate;

// What the template of an object says, null without the component or where it is switched off.
const Blow*     blowOf(world::IObject* object);
const Rumble*   rumbleOf(world::IObject* object);
const Response* responseOf(world::IObject* object);
const Stun*     stunOf(world::IObject* object);
const Down*     downOf(world::IObject* object);
const Flinch*   flinchOf(world::IObject* object);
const Fall*     fallOf(world::IObject* object);
const Presses*  pressesOf(world::IObject* object);
const Meter*    meterOf(world::IObject* object);

// The numbers of a template by its name, also where they are switched off: for the page that sets them. Null: it has none.
Blow*   blowNamed(const std::string& name);
Rumble* rumbleNamed(const std::string& name);
Stun*   stunNamed(const std::string& name);
Flinch* flinchNamed(const std::string& name);
Presses* pressesNamed(const std::string& name);

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_SHAKECOMPONENTS_H

// [CHOSEN, not recovered] docs/camera-shake.md. The three components of a template that say how the view shakes: CameraShakeComp of a weapon, a round or a vehicle, VehicleShakeComp of a
// vehicle, CameraResponseComp of a soldier, a vehicle or a seat. Data of the template alone, no component of the object. The original knows none of them, attaches nothing and leaves their lines out.
#ifndef GAME_FEEL_SHAKECOMPONENTS_H
#define GAME_FEEL_SHAKECOMPONENTS_H

#include "ShakeRules.h"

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

// The numbers stand in no other project's table that is known (docs/camera-shake.md); BF2CE has 61301 to 61304.
typedef ComponentOf<Blow, 61341u, 61342u>     CameraShakeCompTemplate;
typedef ComponentOf<Rumble, 61343u, 61344u>   VehicleShakeCompTemplate;
typedef ComponentOf<Response, 61345u, 61346u> CameraResponseCompTemplate;

// What the template of an object says, null without the component or where it is switched off.
const Blow*     blowOf(world::IObject* object);
const Rumble*   rumbleOf(world::IObject* object);
const Response* responseOf(world::IObject* object);

// The numbers of a template by its name, also where they are switched off: for the page that sets them. Null: it has none.
Blow*   blowNamed(const std::string& name);
Rumble* rumbleNamed(const std::string& name);

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_SHAKECOMPONENTS_H

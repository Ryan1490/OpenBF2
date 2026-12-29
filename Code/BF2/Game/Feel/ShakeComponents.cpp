// [CHOSEN, not recovered] docs/camera-shake.md. The contract is in the header. Both images.
#include "ShakeComponents.h"

#include "FeelEngine.h"
#include "ShakeEngine.h"

#include "../Functions/ModLog.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/ClassFactory.h"
#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/Ids.h"
#include "../../IO/Stream/IStream.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/ObjectTemplateUtil.h"

#include <cstdlib>
#include <memory>

namespace dice {
namespace hfe {
namespace feel {

namespace {

template<class Values> void comes(const Values&, world::IObject*) {}        // nothing to be kept of its objects
template<class Values> void goes(const Values&, world::IObject*) {}
#if !DEDICATED
void comes(const Rumble&, world::IObject* object) { vehicleComes(object); }
void goes(const Rumble&, world::IObject* object) { vehicleGoes(object); }
#endif

template<class Component>
Component* componentOf(const world::IObjectTemplate* made)          // asking for a component changes nothing, though the original has not written so
{
    return made ? static_cast<Component*>(const_cast<world::IObjectTemplate*>(made)->queryComponent(Component::kInterface)) : 0;
}

} // anonymous namespace

template<class Values, unsigned int Class, unsigned int Interface>
void ComponentOf<Values, Class, Interface>::addRef() { ++m_refCount; }
template<class Values, unsigned int Class, unsigned int Interface>
int ComponentOf<Values, Class, Interface>::getRef() { return m_refCount; }
template<class Values, unsigned int Class, unsigned int Interface>
int ComponentOf<Values, Class, Interface>::release()
{
    const int left = --m_refCount;
    if (!left)
        delete this;
    return left;
}
template<class Values, unsigned int Class, unsigned int Interface>
void* ComponentOf<Values, Class, Interface>::queryInterface(unsigned int iid) const
{
    ComponentOf* const self = const_cast<ComponentOf*>(this);
    if (iid == IID_IBase || iid == world::IID_IObjectTemplateComponent || iid == Interface)
        return static_cast<world::IObjectTemplateComponent*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}
template<class Values, unsigned int Class, unsigned int Interface>
unsigned int ComponentOf<Values, Class, Interface>::getClassID() const { return Class; }
template<class Values, unsigned int Class, unsigned int Interface>
unsigned int ComponentOf<Values, Class, Interface>::getInterfaceID() { return Interface; }
template<class Values, unsigned int Class, unsigned int Interface>
world::IObjectComponent* ComponentOf<Values, Class, Interface>::createComponent() { return 0; }
template<class Values, unsigned int Class, unsigned int Interface>
void ComponentOf<Values, Class, Interface>::objectCreated(world::IObject* object) { comes(values, object); }
template<class Values, unsigned int Class, unsigned int Interface>
void ComponentOf<Values, Class, Interface>::objectDestroyed(world::IObject* object) { goes(values, object); }
template<class Values, unsigned int Class, unsigned int Interface>
void ComponentOf<Values, Class, Interface>::setTemplate(world::IObjectTemplate*) {}
template<class Values, unsigned int Class, unsigned int Interface>
void* ComponentOf<Values, Class, Interface>::queryImplementation(unsigned int cid) { return cid == Class ? this : 0; }
template<class Values, unsigned int Class, unsigned int Interface>
bool ComponentOf<Values, Class, Interface>::makeScript(io::IStream* stream)
{
    const std::string text = values.script();
    return stream->write(text.c_str(), static_cast<int>(text.size())) == text.size();
}

template class ComponentOf<Blow, 61341u, 61342u>;
template class ComponentOf<Rumble, 61343u, 61344u>;
template class ComponentOf<Response, 61345u, 61346u>;
template class ComponentOf<Stun, 61347u, 61348u>;
template class ComponentOf<Down, 61349u, 61350u>;
template class ComponentOf<Flinch, 61351u, 61352u>;
template class ComponentOf<Fall, 61353u, 61354u>;
template class ComponentOf<Presses, 61301u, 61302u>;
template class ComponentOf<Meter, 61303u, 61304u>;

namespace {

template<class Component>
auto activeOf(world::IObject* object) -> decltype(&componentOf<Component>(0)->values)
{
    Component* const one = object ? componentOf<Component>(object->getTemplate()) : 0;
    return one && one->values.active ? &one->values : 0;
}

template<class Component>
auto namedOf(const std::string& name) -> decltype(&componentOf<Component>(0)->values)
{
    Component* const one = world::objectTemplateManager ? componentOf<Component>(world::objectTemplateManager->getTemplate(name)) : 0;
    return one ? &one->values : 0;
}

} // anonymous namespace

const Blow*     blowOf(world::IObject* object) { return activeOf<CameraShakeCompTemplate>(object); }
const Rumble*   rumbleOf(world::IObject* object) { return activeOf<VehicleShakeCompTemplate>(object); }
const Response* responseOf(world::IObject* object) { return activeOf<CameraResponseCompTemplate>(object); }
const Stun*     stunOf(world::IObject* object) { return activeOf<ExplosionStunCompTemplate>(object); }
const Down*     downOf(world::IObject* object) { return activeOf<DownStateCompTemplate>(object); }
const Flinch*   flinchOf(world::IObject* object) { return activeOf<HitReactionCompTemplate>(object); }
const Fall*     fallOf(world::IObject* object) { return activeOf<DeathCameraCompTemplate>(object); }
const Presses*  pressesOf(world::IObject* object) { return activeOf<ProjectileSuppressionCompTemplate>(object); }
const Meter*    meterOf(world::IObject* object) { return activeOf<SuppressionMeterCompTemplate>(object); }

Blow*    blowNamed(const std::string& name) { return namedOf<CameraShakeCompTemplate>(name); }
Rumble*  rumbleNamed(const std::string& name) { return namedOf<VehicleShakeCompTemplate>(name); }
Stun*    stunNamed(const std::string& name) { return namedOf<ExplosionStunCompTemplate>(name); }
Flinch*  flinchNamed(const std::string& name) { return namedOf<HitReactionCompTemplate>(name); }
Presses* pressesNamed(const std::string& name) { return namedOf<ProjectileSuppressionCompTemplate>(name); }

namespace {

// ObjectTemplate.<object>.<line>: the component of the template that is being written takes the words.
template<class Component>
class Line : public ConsoleObjectBaseImpl
{
public:
    Line(const char* object, const char* component, const std::string& line) : m_component(component), m_line(line), m_name(std::string(object) + "." + line)
    {
        m_objectName = "ObjectTemplate";
        m_functionName = m_name.c_str();
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 10;
        m_returnType = "std::string";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return world::getActiveTemplate(world::CID_ObjectTemplate) != 0; }
    void executeObjectMethod() override
    {
        world::IObjectTemplate* const made = world::getActiveTemplate(world::CID_ObjectTemplate);
        Component* const              component = componentOf<Component>(made);
        Words                         words;
        std::string                   complaint = std::string("ObjectTemplate.createComponent ") + m_component + " comes first";
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        if (made && (!component || !component->values.says(m_line, words, complaint)))
            modlog::wrong("%s: ObjectTemplate.%s of %s: %s", modlog::where().c_str(), m_name.c_str(), made->getName().c_str(), complaint.c_str());
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    const char* const m_component;
    std::string       m_line, m_name;
};

template<class Component, class Values>
void lines(ConsoleObjectList& list, std::vector<std::unique_ptr<ConsoleObject> >& made, const char* object, const char* component)
{
    for (const std::string& line : Values::lines())
    {
        made.push_back(std::unique_ptr<ConsoleObject>(new Line<Component>(object, component, line)));
        list.push_back(made.back().get());
    }
}

#if !DEDICATED
// openbf2.feel.try <power> [metres] [seconds]: a blast ahead of the player, without one; feel.tryStun [metres], feel.tryHit [per cent of his life] [-1 to 1: from which side] and
// feel.tryPressed [per cent] the same for the others. For whoever sets the numbers of a mod.
class Try : public ConsoleObjectBaseImpl
{
public:
    explicit Try(const char* name, int least) : m_what(name[8])
    {
        m_objectName = "openbf2";
        m_functionName = name;
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = least;
        m_maxNoArgs = 3;
        m_returnType = "std::string";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return true; }
    void executeObjectMethod() override
    {
        float value[3] = { m_what == 'H' ? 25.0f : m_what == 'P' ? 100.0f : 0.0f, m_what == 'H' ? 0.8f : 0.0f, 0.25f };
        for (int i = 0; i < m_argCount && i < 3; ++i)
            value[i] = static_cast<float>(std::atof(m_args[i]->c_str()));
        if (m_what == 'S')
            attemptStun(0, value[0]);
        else if (m_what == 'H')
            attemptHit(0, value[0], value[1] < -1.0f ? -1.0f : value[1] > 1.0f ? 1.0f : value[1]);
        else if (m_what == 'P')
            attemptPressed(0, value[0]);
        else
            attempt(value[0], value[1], value[2]);
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    const char m_what;                      // of the name: nothing, S, H, P
};
#endif

} // anonymous namespace

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList                            list;
    static std::vector<std::unique_ptr<ConsoleObject> > made;
    if (made.empty())
    {
        lines<CameraShakeCompTemplate, Blow>(list, made, "cameraShake", "CameraShakeComp");
        lines<VehicleShakeCompTemplate, Rumble>(list, made, "vehicleShake", "VehicleShakeComp");
        lines<CameraResponseCompTemplate, Response>(list, made, "cameraResponse", "CameraResponseComp");
        lines<ExplosionStunCompTemplate, Stun>(list, made, "explosionStun", "ExplosionStunComp");
        lines<DownStateCompTemplate, Down>(list, made, "downState", "DownStateComp");
        lines<HitReactionCompTemplate, Flinch>(list, made, "hitReaction", "HitReactionComp");
        lines<DeathCameraCompTemplate, Fall>(list, made, "deathCamera", "DeathCameraComp");
        lines<ProjectileSuppressionCompTemplate, Presses>(list, made, "suppression", "ProjectileSuppressionComp");
        lines<SuppressionMeterCompTemplate, Meter>(list, made, "suppressionMeter", "SuppressionMeterComp");
#if !DEDICATED
        static const struct { const char* name; int least; } kTries[] = { { "feel.try", 1 }, { "feel.tryStun", 0 }, { "feel.tryHit", 0 }, { "feel.tryPressed", 0 } };
        for (const auto& one : kTries)
        {
            made.push_back(std::unique_ptr<ConsoleObject>(new Try(one.name, one.least)));
            list.push_back(made.back().get());
        }
#endif
    }
    return list;
}

} // namespace feel
} // namespace hfe
} // namespace dice

template struct dice::hfe::world::ClassFactory<dice::hfe::feel::CameraShakeCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::VehicleShakeCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::CameraResponseCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::ExplosionStunCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::DownStateCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::HitReactionCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::DeathCameraCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::ProjectileSuppressionCompTemplate>;
template struct dice::hfe::world::ClassFactory<dice::hfe::feel::SuppressionMeterCompTemplate>;

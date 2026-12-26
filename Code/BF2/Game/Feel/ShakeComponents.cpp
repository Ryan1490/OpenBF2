// [CHOSEN, not recovered] docs/camera-shake.md. The contract is in the header. Both images.
#include "ShakeComponents.h"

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

void comes(const Blow&, world::IObject*) {}
void comes(const Response&, world::IObject*) {}
void goes(const Blow&, world::IObject*) {}
void goes(const Response&, world::IObject*) {}
#if DEDICATED
void comes(const Rumble&, world::IObject*) {}
void goes(const Rumble&, world::IObject*) {}
#else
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

const Blow* blowOf(world::IObject* object)
{
    const CameraShakeCompTemplate* const one = object ? componentOf<CameraShakeCompTemplate>(object->getTemplate()) : 0;
    return one && one->values.active ? &one->values : 0;
}

const Rumble* rumbleOf(world::IObject* object)
{
    const VehicleShakeCompTemplate* const one = object ? componentOf<VehicleShakeCompTemplate>(object->getTemplate()) : 0;
    return one && one->values.active ? &one->values : 0;
}

const Response* responseOf(world::IObject* object)
{
    const CameraResponseCompTemplate* const one = object ? componentOf<CameraResponseCompTemplate>(object->getTemplate()) : 0;
    return one && one->values.active ? &one->values : 0;
}

Blow* blowNamed(const std::string& name)
{
    CameraShakeCompTemplate* const one = world::objectTemplateManager ? componentOf<CameraShakeCompTemplate>(world::objectTemplateManager->getTemplate(name, world::CID_ObjectTemplate)) : 0;
    return one ? &one->values : 0;
}

Rumble* rumbleNamed(const std::string& name)
{
    VehicleShakeCompTemplate* const one = world::objectTemplateManager ? componentOf<VehicleShakeCompTemplate>(world::objectTemplateManager->getTemplate(name, world::CID_ObjectTemplate)) : 0;
    return one ? &one->values : 0;
}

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
// openbf2.feel.try <power> [metres] [seconds]: a blast ahead of the player, without one. For whoever sets the numbers of a mod.
class Try : public ConsoleObjectBaseImpl
{
public:
    Try()
    {
        m_objectName = "openbf2";
        m_functionName = "feel.try";
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 1;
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
        float value[3] = { 0.0f, 0.0f, 0.25f };
        for (int i = 0; i < m_argCount && i < 3; ++i)
            value[i] = static_cast<float>(std::atof(m_args[i]->c_str()));
        attempt(value[0], value[1], value[2]);
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS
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
#if !DEDICATED
        made.push_back(std::unique_ptr<ConsoleObject>(new Try));
        list.push_back(made.back().get());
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

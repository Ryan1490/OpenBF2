// [CHOSEN, not recovered] docs/screens.md. ObjectTemplate.camera.*, ObjectTemplate.screen.* of a template, Object.cameraName and Object.screenCameras of one that stands in a
// level. Not recovered Battlefield 2 1.50 commands; the original leaves such lines out. Both images.
#include "../../Core/ConsoleObjectMacro.h"

#include "CameraBook.h"
#include "CameraEngine.h"

#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTemplateUtil.h"

#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace cameras {

namespace {

class Line : public ConsoleObjectBaseImpl
{
public:
    enum Of { Template, Name, Shows };

    Line(Of of, const std::string& name) : m_of(of), m_name(name)
    {
        m_objectName = of == Template ? "ObjectTemplate" : "Object";
        m_functionName = m_name.c_str();
        m_access = of == Template ? 1 : 2;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 10;
        m_returnType = "void";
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
    bool isObjectActive() const override
    {
        return m_of == Template ? world::getActiveTemplate(world::CID_ObjectTemplate) != 0 : world::objectManager && world::objectManager->getActiveObject() != 0;
    }
    void executeObjectMethod() override
    {
        std::vector<std::string> words;
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        if (m_of == Template)
        {
            if (world::IObjectTemplate* const one = world::getActiveTemplate(world::CID_ObjectTemplate))
                says(one->getName(), m_name, words);
            return;
        }
        world::IObject* const object = world::objectManager ? world::objectManager->getActiveObject() : 0;
        if (object && m_of == Name && words.size() == 1)
            called(*object, words[0]);
        else if (object && m_of == Shows && !words.empty())
            shows(*object, words);
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    Of          m_of;
    std::string m_name;
};

} // anonymous namespace

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList                   list;
    static std::vector<std::unique_ptr<Line> > made;
    if (made.empty())
    {
        for (const std::string& what : CameraBook::lines())
            made.push_back(std::unique_ptr<Line>(new Line(Line::Template, what)));
        made.push_back(std::unique_ptr<Line>(new Line(Line::Name, "cameraName")));
        made.push_back(std::unique_ptr<Line>(new Line(Line::Shows, "screenCameras")));
        for (const std::unique_ptr<Line>& one : made)
            list.push_back(one.get());
    }
    return list;
}

} // namespace cameras
} // namespace hfe
} // namespace dice

// [CHOSEN, not recovered] docs/visions.md. ObjectTemplate.vision.* and ObjectTemplate.heat.* of a template. Not recovered Battlefield 2 1.50 commands; the original leaves such
// lines out. Both images.
#include "../../Core/ConsoleObjectMacro.h"

#include "VisionEngine.h"

#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/ObjectTemplateUtil.h"

#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace vision {

namespace {

class Line : public ConsoleObjectBaseImpl
{
public:
    explicit Line(const std::string& name) : m_name(name)
    {
        m_objectName = "ObjectTemplate";
        m_functionName = m_name.c_str();
        m_access = 1;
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
    bool isObjectActive() const override { return world::getActiveTemplate(world::CID_ObjectTemplate) != 0; }
    void executeObjectMethod() override
    {
        std::vector<std::string> words;
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        if (world::IObjectTemplate* const one = world::getActiveTemplate(world::CID_ObjectTemplate))
            says(one->getName(), m_name, words);
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    std::string m_name;
};

} // anonymous namespace

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList                   list;
    static std::vector<std::unique_ptr<Line> > made;
    if (made.empty())
        for (const std::string& what : VisionBook::lines())
        {
            made.push_back(std::unique_ptr<Line>(new Line(what)));
            list.push_back(made.back().get());
        }
    return list;
}

} // namespace vision
} // namespace hfe
} // namespace dice

// [CHOSEN, not recovered] docs/command-assets.md. ObjectTemplate.asset.*: what a mod or a level writes of an asset of the commander, after its template has been made or
// is the active one. Not recovered Battlefield 2 1.50 commands; the original leaves such lines out. Both images.
#include "../../Core/ConsoleObjectMacro.h"

#include "AssetEngine.h"

#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/ObjectTemplateUtil.h"

#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace command {

namespace {

// A post's control object, the crate, or the vehicle that falls.
world::IObjectTemplate* activeOne(const char*& type)
{
    static const struct { unsigned int id; const char* type; } kinds[] = {
        { world::CID_RemoteControlledObjectTemplate, "" }, { world::CID_SupplyObjectTemplate, "SupplyObject" }, { world::CID_DropVehicleTemplate, "DropVehicle" } };
    for (const auto& one : kinds)
        if (world::IObjectTemplate* const found = world::getActiveTemplate(one.id))
        {
            type = one.type;
            return found;
        }
    return 0;
}

class Line : public ConsoleObjectBaseImpl
{
public:
    explicit Line(const std::string& what) : m_what(what), m_name("asset." + what)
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
    bool isObjectActive() const override
    {
        const char* type = 0;
        return activeOne(type) != 0;
    }
    void executeObjectMethod() override
    {
        const char* type = 0;
        world::IObjectTemplate* const one = activeOne(type);
        std::vector<std::string> words(1, m_what);
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        if (!one)
            return;
        if (*type)
            templateIs(one->getName(), type);
        templateSays(one->getName(), words);
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    std::string m_what, m_name;
};

} // anonymous namespace

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& assetConsoleObjects()
{
    static ConsoleObjectList list;
    static std::vector<std::unique_ptr<Line> > made;
    if (made.empty())
        for (const std::string& what : AssetBook::lines())
        {
            made.push_back(std::unique_ptr<Line>(new Line(what)));
            list.push_back(made.back().get());
        }
    return list;
}

} // namespace command
} // namespace hfe
} // namespace dice

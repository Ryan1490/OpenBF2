// [CHOSEN, not recovered] docs/navmesh.md: the aiSettings commands of the navigation mesh. Included by AIModuleConsole.inc,
// whose macros these use.

SetConsoleClassDefaults aiSettingsNavmeshDefaults("aiSettings", 2, 0);

// aiSettings.navigationSystem Legacy|Advanced
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassNavigationSystem
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("navigationSystem", 0, 1, 1, "void", false)
            m_argTypes[0] = "std::string";
    AIMODULE_CC_TAIL(1)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        ::dice::hfe::ai::NavmeshSystem::instance().select(BF2_CC_ARG(std::string, 0));
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        AIMODULE_CC_EXTRACT(std::string, 1)
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
BF2_CC_NAME consoleObjectNavigationSystem;

// aiSettings.setNavmesh <name> <value>
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassSetNavmesh
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("setNavmesh", 0, 2, 2, "void", false)
            m_argTypes[0] = "std::string";
            m_argTypes[1] = "std::string";
    AIMODULE_CC_TAIL(2)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        ::dice::hfe::ai::NavmeshSystem::instance().set(BF2_CC_ARG(std::string, 0), BF2_CC_ARG(std::string, 1));
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        AIMODULE_CC_EXTRACT(std::string, 1)
        AIMODULE_CC_EXTRACT(std::string, 2)
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
BF2_CC_NAME consoleObjectSetNavmesh;

// The changes by hand, the lines of a level's AI/Navmesh.ai (NavmeshEdits.h):
//   aiSettings.closeNavmesh <x/y/z> <radius> [<bodies>]
//   aiSettings.openNavmesh <x/y/z> <radius> [<bodies>]
//   aiSettings.avoidNavmesh <x/y/z> <radius> [<2|4|8>] [<bodies>]
//   aiSettings.layNavmesh <x/y/z> <x/y/z> [<width>] [<bodies>]
//   aiSettings.joinNavmesh <x/y/z> <x/y/z> [<walk|jump|fall>] [<0|1: both ways>] [<bodies>]
//   aiSettings.ignoreNavmesh <template> [<bodies>]
// <bodies>: soldier, jeep, armour, tank, boat, vehicles, all, or several as in jeep+armour.
// Any number of words goes through, as they stand: NavmeshEdits says what is wrong with a line and leaves it out.
class ConsoleClassEditNavmesh : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    explicit ConsoleClassEditNavmesh(const char* name)
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = name;
        m_type           = 0;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 10;
        m_returnType     = "void";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        for (int i = 0; i < 10; ++i)
            m_argTypes[i] = "std::string";
    AIMODULE_CC_TAIL(10)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        std::vector<std::string> values;
        for (int i = 0; i < m_argCount && i < 10; ++i)
            values.push_back(BF2_CC_ARG(std::string, i));
        ::dice::hfe::ai::NavmeshSystem::instance().edit(m_functionName, values);
    }
    virtual void setArgFromString(int, const std::string&) {}       // none of them is anything but text
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
ConsoleClassEditNavmesh consoleObjectCloseNavmesh("closeNavmesh");
ConsoleClassEditNavmesh consoleObjectOpenNavmesh("openNavmesh");
ConsoleClassEditNavmesh consoleObjectAvoidNavmesh("avoidNavmesh");
ConsoleClassEditNavmesh consoleObjectLayNavmesh("layNavmesh");
ConsoleClassEditNavmesh consoleObjectJoinNavmesh("joinNavmesh");
ConsoleClassEditNavmesh consoleObjectIgnoreNavmesh("ignoreNavmesh");

// aiSettings.prepareNavmeshes [<level> ...]
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassPrepareNavmeshes
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("prepareNavmeshes", 0, 0, 10, "void", false)
            for (int i = 0; i < 10; ++i)
                m_argTypes[i] = "std::string";
    AIMODULE_CC_TAIL(10)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        std::vector<std::string> levels;
        for (int i = 0; i < m_argCount && i < 10; ++i)
            levels.push_back(BF2_CC_ARG(std::string, i));
        ::dice::hfe::ai::NavmeshSystem::instance().prepareRotation(levels);
    }
    virtual void setArgFromString(int, const std::string&) {}
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
BF2_CC_NAME consoleObjectPrepareNavmeshes;

// aiSettings.showNavmesh <distance> [<soldier|jeep|armour|tank|boat>]
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassShowNavmesh
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("showNavmesh", 0, 1, 2, "void", false)
            m_argTypes[0] = "float";
            m_argTypes[1] = "std::string";
    AIMODULE_CC_TAIL(2)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        ::dice::hfe::ai::NavmeshSystem::instance().show(BF2_CC_ARG(float, 0),
                                                        m_argCount > 1 ? BF2_CC_ARG(std::string, 1) : std::string("soldier"));
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        AIMODULE_CC_EXTRACT(float, 1)
        AIMODULE_CC_EXTRACT(std::string, 2)
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
BF2_CC_NAME consoleObjectShowNavmesh;

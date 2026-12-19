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

// aiSettings.closeNavmesh <x/y/z> <radius>
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassCloseNavmesh
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("closeNavmesh", 0, 2, 2, "void", false)
            m_argTypes[0] = "hfe::Vec3";
            m_argTypes[1] = "float";
    AIMODULE_CC_TAIL(2)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        ::dice::hfe::ai::NavmeshSystem::instance().shut(BF2_CC_ARG(::dice::hfe::Vec3, 0), BF2_CC_ARG(float, 1));
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        AIMODULE_CC_EXTRACT(::dice::hfe::Vec3, 1)
        AIMODULE_CC_EXTRACT(float, 2)
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
BF2_CC_NAME consoleObjectCloseNavmesh;

// aiSettings.joinNavmesh <x/y/z> <x/y/z> [<walk|jump|fall>] [<0|1: both ways>]
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassJoinNavmesh
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("joinNavmesh", 0, 2, 4, "void", false)
            m_argTypes[0] = "hfe::Vec3";
            m_argTypes[1] = "hfe::Vec3";
            m_argTypes[2] = "std::string";
            m_argTypes[3] = "int";
    AIMODULE_CC_TAIL(4)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        ::dice::hfe::ai::NavmeshSystem::instance().addWay(BF2_CC_ARG(::dice::hfe::Vec3, 0), BF2_CC_ARG(::dice::hfe::Vec3, 1),
                                                          m_argCount > 2 ? BF2_CC_ARG(std::string, 2) : std::string("jump"),
                                                          m_argCount > 3 && BF2_CC_ARG(int, 3) != 0);
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        AIMODULE_CC_EXTRACT(::dice::hfe::Vec3, 1)
        AIMODULE_CC_EXTRACT(::dice::hfe::Vec3, 2)
        AIMODULE_CC_EXTRACT(std::string, 3)
        AIMODULE_CC_EXTRACT(int, 4)
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
BF2_CC_NAME consoleObjectJoinNavmesh;

// aiSettings.prepareNavmeshes
#undef BF2_CC_NAME
#define BF2_CC_NAME ConsoleClassPrepareNavmeshes
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl
{
    BF2_CC_HEAD_NAMED("prepareNavmeshes", 0, 0, 0, "void", false)
    AIMODULE_CC_TAIL(0)
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        ::dice::hfe::ai::NavmeshSystem::instance().prepareRotation();
    }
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

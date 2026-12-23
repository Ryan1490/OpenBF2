// [CHOSEN] Macro names reconstruct dice's generator; expansion behavior is recovered from the ELF.
// Each binding registers an anonymous ConsoleClass<line> instance. Preserve one-based argument indices,
// base m_args access, type spelling, optional-argument dispatch and the binding's activity check.
#ifndef CORE_CONSOLEOBJECTMACRO_H
#define CORE_CONSOLEOBJECTMACRO_H

#include "ConsoleObjectBase.h"
#include "ConsoleObjects.h"
#include <string>
#include <sstream>
#include <type_traits>
#include <utility>
#include <list>

namespace dice {
namespace hfe {

namespace world { enum VehicleCategory : int; }

typedef std::list<ConsoleObject*> ConsoleObjectList;

// [CHOSEN] shape. In the original each translation unit has its OWN file-scope list and the owning
// module registers exactly that one. A keyed accessor preserves the property callers depend on -
// init() and close() must see the same list - without inventing a global per file. Same reasoning as
// ModuleRegistry.cpp's listAt(). Function-local static, so it exists before any generated ctor runs.
ConsoleObjectList& consoleBindingList(const char* tag);

// Module-local registration wrappers append the supplied binding before the list header.
// The helper and template parameter names are [INFERRED]. ListOwner retains the
// existing native keyed-list policy; retail's wrappers name file-scope lists.
// BF2.exe 0x004110A6.
// BF2.exe 0x0043479A.
// BF2.exe 0x004377A6.
// BF2.exe 0x005498EB.
// BF2.exe 0x0054DE7F.
// BF2.exe 0x0055031E.
// BF2.exe 0x0055F93C.
// BF2.exe 0x005771DD.
// BF2.exe 0x0057F400.
// BF2.exe 0x005835EB.
// BF2.exe 0x005846C1.
// BF2.exe 0x0075C949.
// BF2.exe 0x007702CA.
// BF2.exe 0x00801450.
template<class ListOwner>
void appendConsoleBinding(ConsoleObject* object)
{
    ListOwner::list().push_back(object);
}

// The three globals SetConsoleClassDefaults writes (ELF 0x8ABBC30 / 34 / 38).
const char*   consoleDefaultName();
unsigned int  consoleDefaultAccess();
unsigned char consoleDefaultCategory();

#if defined(BF2_IMAGE_RENDDX9)
// The defaults' object name as passed, before the first character is lowercased (RendDX9 PE
// 0x10247C20; ELF ConsoleObject::mDefaultStaticObjectName). Four RendDX9 binding constructors
// read it. Defined by the RendDX9 image's copy in Code/RendDX9Abi/NativeConsoleObjects.cpp.
const char*   consoleDefaultStaticName();
#endif

// Where BF2_CC_CONVERT extracts one console argument: its persistent per-type static. Every image extracts straight
// into the static with no stream-state test: RendDX9.dll PE 0x10054B20 (bool), BF2.exe PE 0x00411DD1
// (bool) and PE 0x00411CEC (float), Linux bf2 ELF 0x08822DE0 (std::string) and ELF 0x087609E0 (int).
// Their libraries (MSVCP71, GCC 3.x libstdc++) leave a scalar target unchanged when the read fails or
// is out of range; C++11 libraries store 0 or the range limit there instead. [PLATFORM] Scalars are
// therefore read through a local that starts as the stored value and stored only when the read
// succeeds, which gives the retail result on every library. Every other type (std::string, the Vec
// types, the template proxies) is extracted in place, partial component writes included, as retail.
// VehicleCategory's reader always writes its result, including the no-category
// sentinel after a failed token read (ELF 0x0857CE60). Its binding extracts directly
// into the static and publishes that same address (0x0854F7DC..0x0854F7F5).
template<class T, bool IsScalar = std::is_scalar<T>::value &&
                                  !std::is_same<T, world::VehicleCategory>::value>
struct ConsoleArgumentSlot
{
    explicit ConsoleArgumentSlot(T& stored) : m_target(stored) {}
    T&   target() { return m_target; }
    void commit(bool) {}

    T& m_target;
};

template<class T>
struct ConsoleArgumentSlot<T, true>
{
    explicit ConsoleArgumentSlot(T& stored) : m_stored(stored), m_value(stored) {}
    T&   target() { return m_value; }
    void commit(bool succeeded) { if (succeeded) m_stored = m_value; }

    T& m_stored;
    T  m_value;
};

#if defined(_WIN32) && !DEDICATED && defined(_MSC_VER) && _MSC_VER > 1310
// [PLATFORM] [CHOSEN, not recovered] The shipped client calls MSVCP71's operator>>(float&)
// (BF2.exe imports ...QAEAAV01@AAM@Z, not the double overload), which parses through a double
// before narrowing. A modern CRT's direct float extraction can change near-midpoint values and
// reject values that only exceed the float range, so newer toolchains read a double here. The
// VC7.1 matching build keeps the retail float extraction. Preserve failed reads.
template<>
struct ConsoleArgumentSlot<float, true>
{
    explicit ConsoleArgumentSlot(float& stored) : m_stored(stored), m_value(stored) {}
    double& target() { return m_value; }
    void    commit(bool succeeded) { if (succeeded) m_stored = static_cast<float>(m_value); }

    float& m_stored;
    double m_value;
};
#endif

// Token paste with __LINE__ needs two levels, or you paste the literal text
#define BF2_CC_CAT2(a, b)  a##b
#define BF2_CC_CAT(a, b)   BF2_CC_CAT2(a, b)
#define BF2_CC_NAME        BF2_CC_CAT(ConsoleClass, __LINE__)
#define BF2_CC_INSTANCE    BF2_CC_CAT(s_consoleClass, __LINE__)

// Sets this file's console defaults. The first name character is lowercased for command lookup.
#define BF2_CONSOLE_OBJECT(objectName, accessLevel, categoryId)                                    \
    static ::dice::hfe::SetConsoleClassDefaults                                                    \
        BF2_CC_CAT(s_consoleDefaults, __LINE__)((objectName), (accessLevel), (categoryId));

// Converts one-based arguments into persistent per-type storage, extracting straight into it (see
// ConsoleArgumentSlot). String extraction takes one token; normal string arguments bypass
// this through execute's raw branch.
#define BF2_CC_CONVERT(T, oneBasedIndex)                                                           \
        if (index == (oneBasedIndex))                                                              \
        {                                                                                          \
            static T s;                                                                            \
            std::istringstream in(value);                                                          \
            ::dice::hfe::ConsoleArgumentSlot<T> slot(s);                                           \
            in >> slot.target();                                                                   \
            slot.commit(!in.fail());                                                               \
            m_args[(oneBasedIndex) - 1] = reinterpret_cast<std::string*>(&s);                      \
        }

// The executor's read of argument slot i (zero-based). For std::string this is exactly the raw
// pointer execute() planted; for a converting type the slot holds the typed static's address that
// BF2_CC_CONVERT planted - 559's executor reads both through the same slots.
// Macros copy supplied argument slots in declaration order before writing the result flag,
// then evaluate defaults and the target expression. GET and zero-argument arms write the flag
// before evaluating their target. Proxy forms snapshot the pointer stored in the proxy.
// ELF 0x08679000/0x08686900 (values), 0x0851D7B0/0x0851EB70 (optional inputs),
// 0x08803AF0/0x0880FA10 (proxies); BF2.exe 0x00555018 / dedicated PE 0x004E7980.
// Keep aggregate and string locals alive through the call; a slot reference loses that snapshot.
#define BF2_CC_ARG(T, zeroBasedIndex)  (*reinterpret_cast<T*>(m_args[(zeroBasedIndex)]))

// Constructor helpers. Fill m_argTypes between the head and tail so the conversion loop
// never reads uninitialized type pointers during static initialization.

// typeVal: 0 = method, 1 = set/get property (see the m_type table in ConsoleObjectBase.h).
// min/max: the accepted argc range; a property is 0..1 (127/242 ctors), an optional-argument
// method stores its real span (559 stores 2 and 3; 626 stores 1 and 9).
#define BF2_CC_HEAD(fnName, typeVal, minArgs, maxArgs, retTypeName, isDyn)                         \
    public:                                                                                        \
        BF2_CC_NAME()                                                                              \
        {                                                                                          \
            m_objectName     = ::dice::hfe::consoleDefaultName();                                  \
            m_access         = ::dice::hfe::consoleDefaultAccess();                                \
            m_category       = ::dice::hfe::consoleDefaultCategory();                              \
            m_functionName   = #fnName;                                                            \
            m_type           = (typeVal);                                                          \
            m_minNoArgs      = (minArgs);                                                          \
            m_maxNoArgs      = (maxArgs);                                                          \
            m_returnType     = (retTypeName);                                                      \
            m_hasReturnValue = false;                                                              \
            m_isDynamic      = (isDyn);

// Same generated constructor shape, but with a quoted console spelling. SupplyObjectTemplate's
// property is literally `3dMapIcon`, which cannot be supplied as a C++ preprocessor identifier.
#define BF2_CC_HEAD_NAMED(fnNameLiteral, typeVal, minArgs, maxArgs, retTypeName, isDyn)             \
    public:                                                                                        \
        BF2_CC_NAME()                                                                              \
        {                                                                                          \
            m_objectName     = ::dice::hfe::consoleDefaultName();                                  \
            m_access         = ::dice::hfe::consoleDefaultAccess();                                \
            m_category       = ::dice::hfe::consoleDefaultCategory();                              \
            m_functionName   = (fnNameLiteral);                                                    \
            m_type           = (typeVal);                                                          \
            m_minNoArgs      = (minArgs);                                                          \
            m_maxNoArgs      = (maxArgs);                                                          \
            m_returnType     = (retTypeName);                                                      \
            m_hasReturnValue = false;                                                              \
            m_isDynamic      = (isDyn);

#define BF2_CC_TAIL(nArgs, listTag)                                                                \
            for (int i = 0; i < (nArgs); ++i)                                                      \
                m_argNeedsConversion[i] =                                                          \
                    (std::string(m_argTypes[i]) == "std::string") ? 0 : -1;                        \
            struct BindingListOwner                                                               \
            { static ::dice::hfe::ConsoleObjectList& list()                                         \
                { return ::dice::hfe::consoleBindingList(listTag); } };                             \
            ::dice::hfe::appendConsoleBinding<BindingListOwner>(this);                              \
        }

// Default metadata hooks for bindings without ranges. Ranged bindings use BF2_CC_RANGED_HOOKS instead.
#define BF2_CC_COMMON_HOOKS                                                                        \
    virtual bool objectHasRange() const { return false; }                                          \
    virtual std::pair<const void*, const void*> getObjectRange() const                             \
        { return std::pair<const void*, const void*>(0, 0); }                                      \
    virtual std::pair<std::string, std::string> getObjectRangeAsString() const                     \
        { return std::pair<std::string, std::string>(); }                                          \
    virtual void checkObjectRange(bool) { }

// Publishes numeric enum bounds and their addresses. execute() requests clamping; upper
// sentinel values are included. ELF 0x85CADD0/0x85CAE10/0x85CB0F0 use 0 through 64.
#define BF2_CC_RANGED_HOOKS(T, minValue, maxValue)                                                 \
    virtual bool objectHasRange() const { return true; }                                           \
    virtual std::pair<const void*, const void*> getObjectRange() const                             \
    {                                                                                              \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        return std::pair<const void*, const void*>(&m_rangeMin, &m_rangeMax);                      \
    }                                                                                              \
    virtual std::pair<std::string, std::string> getObjectRangeAsString() const                     \
    {                                                                                              \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        std::ostringstream minText;                                                                \
        std::ostringstream maxText;                                                                \
        minText << m_rangeMin;                                                                     \
        maxText << m_rangeMax;                                                                     \
        return std::pair<std::string, std::string>(minText.str(), maxText.str());                  \
    }                                                                                              \
    virtual void checkObjectRange(bool clamp)                                                     \
    {                                                                                              \
        if (m_argCount < 1)                                                                        \
            return;                                                                                \
        T& value = BF2_CC_ARG(T, 0);                                                               \
        const int numeric = static_cast<int>(value);                                               \
        if (clamp && numeric < (minValue))                                                         \
            value = static_cast<T>(minValue);                                                      \
        else if (clamp && numeric > (maxValue))                                                    \
            value = static_cast<T>(maxValue);                                                      \
    }

// The formatting override for a binding that returns a value - 127's 474-byte shape: empty string
// unless the executor set the flag, else the value through an ostringstream with no manipulators
// (so bool prints 1/0, float prints 6 significant digits - the same defaults the .con constant
// helpers in ModuleRegistry.cpp document).
#define BF2_CC_RETURN_AS_STRING                                                                    \
    virtual std::string getReturnValueAsString() const                                             \
    {                                                                                              \
        if (!m_hasReturnValue)                                                                     \
            return std::string();                                                                  \
        std::ostringstream out;                                                                    \
        out << m_returnValue;                                                                      \
        return out.str();                                                                          \
    }

// The 33-byte constant form the void bindings carry (same code as the base's, overridden anyway -
// uniform emission again; ConsoleClass162's at 0x83E9800).
#define BF2_CC_NO_RETURN_AS_STRING                                                                 \
    virtual std::string getReturnValueAsString() const { return std::string(); }

// isDynamic is stored metadata, independent of activity and receiver availability. These void
// method constructors store false at +0xA1 (ELF sound.removeAllTriggers 0x83D9060,
// controlMap.create 0x8506D67, Vars.set 0x85713EA). Console.isDynamic reads it via
// ConsoleObjectBaseImpl::isDynamic (0x83BE9A0) and publishes "0" or "1" (0x84FEAE0).
// Returning methods choose their flag separately; it does not describe result publication.
// Registers a fixed-arity void command that is always active.
// Bindings whose receiver may be absent must use an activeExpr variant.
#define BF2_CONSOLE_METHOD_1(fnName, target, A0, listTag)                                          \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 1, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 1) return;      /* outside the range: nothing, no diagnostic */          \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0);                                                                        \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#define BF2_CONSOLE_METHOD_2(fnName, target, A0, A1, listTag)                                      \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 2, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 2) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0, argument1);                                              \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Binds a zero-argument command with an availability check and no return value.
#define BF2_CONSOLE_METHOD_0_ACTIVE(fnName, target, activeExpr, listTag)                            \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 0, 0, "void", false)                                                     \
    BF2_CC_TAIL(0, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 0) return;                                                               \
        m_hasReturnValue = false;                                                                  \
        target();                                                                                  \
    }                                                                                              \
    virtual void setArgFromString(int, const std::string&) { }                                     \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a static zero-argument void command with a receiver-availability check.
#define BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(fnName, target, activeExpr, listTag)                     \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 0, 0, "void", false)                                                    \
    BF2_CC_TAIL(0, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 0) return;                                                               \
        m_hasReturnValue = false;                                                                  \
        target();                                                                                  \
    }                                                                                              \
    virtual void setArgFromString(int, const std::string&) { }                                     \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a zero-argument command with a typed result and receiver-availability check.
#define BF2_CONSOLE_METHOD_0_RET_ACTIVE(fnName, target, RET, activeExpr, listTag)                   \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 0, 0, #RET, true)                                                       \
    BF2_CC_TAIL(0, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 0) return;                                                               \
        m_hasReturnValue = true;                                                                   \
        m_returnValue = target();                                                                  \
    }                                                                                              \
    virtual void setArgFromString(int, const std::string&) { }                                     \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// A file-static zero-argument command returning a value through an existing receiver.
#define BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(fnName, target, RET, activeExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 0, 0, #RET, false) \
    BF2_CC_TAIL(0, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount != 0) return; \
        m_hasReturnValue = true; m_returnValue = target(); \
    } \
    void setArgFromString(int, const std::string&) {} \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Binds a two-argument command with an availability check.
#define BF2_CONSOLE_METHOD_2_ACTIVE(fnName, target, activeExpr, A0, A1, listTag)                    \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 2, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 2) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0, argument1);                                              \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a one-argument void command with a receiver-availability check.
#define BF2_CONSOLE_METHOD_1_ACTIVE(fnName, target, activeExpr, A0, listTag)                        \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 1, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 1) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0);                                                                        \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Captures the argument before publishing the result flag or evaluating the target expression.
#define BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(fnName, target, activeExpr, A0, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 1, 1, "void", false) \
        m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount != 1) return; \
        const A0 argument = BF2_CC_ARG(A0, 0); \
        m_hasReturnValue = false; \
        target(argument); \
    } \
    virtual void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Captures both arguments in their declared order before evaluating the target expression.
#define BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(fnName, target, activeExpr, A0, A1, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 2, 2, "void", false) \
        m_argTypes[0] = #A0; m_argTypes[1] = #A1; \
    BF2_CC_TAIL(2, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount != 2) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        m_hasReturnValue = false; \
        target(argument0, argument1); \
    } \
    virtual void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Captures one input before publishing a result or evaluating the target expression.
#define BF2_CONSOLE_METHOD_1_VALUE_RET_ACTIVE(fnName, target, RET, activeExpr, A0, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 1, 1, #RET, true) \
        m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() \
    { \
        if (m_argCount != 1) return; \
        const A0 argument = BF2_CC_ARG(A0, 0); \
        m_hasReturnValue = true; \
        m_returnValue = target(argument); \
    } \
    void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Captures both inputs before publishing a result or evaluating the target expression.
#define BF2_CC_METHOD_2_VALUE_RET(fnName, target, RET, activeExpr, dynamicFlag, A0, A1, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 2, 2, #RET, dynamicFlag) \
        m_argTypes[0] = #A0; m_argTypes[1] = #A1; \
    BF2_CC_TAIL(2, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() \
    { \
        if (m_argCount != 2) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        m_hasReturnValue = true; \
        m_returnValue = target(argument0, argument1); \
    } \
    void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

#define BF2_CONSOLE_METHOD_2_VALUE_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, listTag) \
    BF2_CC_METHOD_2_VALUE_RET(fnName, target, RET, activeExpr, true, A0, A1, listTag)

#define BF2_CONSOLE_METHOD_2_VALUE_RET(fnName, target, RET, A0, A1, listTag) \
    BF2_CC_METHOD_2_VALUE_RET(fnName, target, RET, true, false, A0, A1, listTag)

// Captures three inputs in declaration order before selecting a receiver.
#define BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(fnName, target, activeExpr, A0, A1, A2, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 3, 3, "void", false) \
        m_argTypes[0] = #A0; m_argTypes[1] = #A1; m_argTypes[2] = #A2; \
    BF2_CC_TAIL(3, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() \
    { \
        if (m_argCount != 3) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        const A2 argument2 = BF2_CC_ARG(A2, 2); \
        m_hasReturnValue = false; \
        target(argument0, argument1, argument2); \
    } \
    void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) BF2_CC_CONVERT(A2, 3) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Captures four inputs in declaration order before selecting a receiver.
#define BF2_CONSOLE_METHOD_4_VALUE_ACTIVE(fnName, target, activeExpr, A0, A1, A2, A3, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 4, 4, "void", false) \
        m_argTypes[0] = #A0; m_argTypes[1] = #A1; m_argTypes[2] = #A2; m_argTypes[3] = #A3; \
    BF2_CC_TAIL(4, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() \
    { \
        if (m_argCount != 4) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        const A2 argument2 = BF2_CC_ARG(A2, 2); \
        const A3 argument3 = BF2_CC_ARG(A3, 3); \
        m_hasReturnValue = false; \
        target(argument0, argument1, argument2, argument3); \
    } \
    void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) BF2_CC_CONVERT(A2, 3) BF2_CC_CONVERT(A3, 4) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// The optional third input is captured only when supplied; the target owns its default.
#define BF2_CONSOLE_METHOD_2_3_VALUE_ACTIVE(fnName, target, activeExpr, A0, A1, A2, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 2, 3, "void", false) \
        m_argTypes[0] = #A0; m_argTypes[1] = #A1; m_argTypes[2] = #A2; \
    BF2_CC_TAIL(3, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() \
    { \
        const int argumentCount = m_argCount; \
        if (argumentCount != 2 && argumentCount != 3) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        if (argumentCount == 2) \
        { \
            m_hasReturnValue = false; \
            target(argument0, argument1); \
        } \
        else \
        { \
            const A2 argument2 = BF2_CC_ARG(A2, 2); \
            m_hasReturnValue = false; \
            target(argument0, argument1, argument2); \
        } \
    } \
    void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) BF2_CC_CONVERT(A2, 3) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Captures five arguments in declaration order before publishing the result flag.
#define BF2_CONSOLE_METHOD_5_VALUE_ACTIVE(fnName, target, activeExpr, A0, A1, A2, A3, A4, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 5, 5, "void", false) \
        m_argTypes[0] = #A0; m_argTypes[1] = #A1; m_argTypes[2] = #A2; \
        m_argTypes[3] = #A3; m_argTypes[4] = #A4; \
    BF2_CC_TAIL(5, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount != 5) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        const A2 argument2 = BF2_CC_ARG(A2, 2); \
        const A3 argument3 = BF2_CC_ARG(A3, 3); \
        const A4 argument4 = BF2_CC_ARG(A4, 4); \
        m_hasReturnValue = false; \
        target(argument0, argument1, argument2, argument3, argument4); \
    } \
    virtual void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) BF2_CC_CONVERT(A2, 3) \
      BF2_CC_CONVERT(A3, 4) BF2_CC_CONVERT(A4, 5) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// File-static generated methods use the same executors as the active fixed-arity families, but
// carry m_isDynamic=false. GameLogic's content vocabulary is the recovered exemplar.
#define BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(fnName, target, activeExpr, A0, listTag)                 \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 1, "void", false)                                                    \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 1) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0);                                                                        \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#define BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(fnName, target, activeExpr, A0, A1, listTag)             \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 2, "void", false)                                                    \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 2) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0, argument1);                                              \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#define BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(fnName, target, activeExpr, A0, A1, A2, listTag)         \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 3, 3, "void", false)                                                    \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 3) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        const A2 argument2 = BF2_CC_ARG(A2, 2);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0, argument1, argument2);                           \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#define BF2_CONSOLE_METHOD_4_STATIC_ACTIVE(fnName, target, activeExpr, A0, A1, A2, A3, listTag)     \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 4, 4, "void", false)                                                    \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
            m_argTypes[3] = #A3;                                                                   \
    BF2_CC_TAIL(4, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 4) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        const A2 argument2 = BF2_CC_ARG(A2, 2);                                                   \
        const A3 argument3 = BF2_CC_ARG(A3, 3);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0, argument1, argument2, argument3);        \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
        BF2_CC_CONVERT(A3, 4)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a static void command accepting one or two arguments. Any target result is discarded.
#define BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE(fnName, target, activeExpr, A0, A1, listTag)           \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 2, "void", false)                                                    \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0);                                                                    \
        }                                                                                          \
        else if (m_argCount == 2)                                                                  \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1);                                                         \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a static void command accepting one or two arguments. The one-argument arm uses the
// target's C++ default argument; both arms gate on activeExpr.
#define BF2_CONSOLE_METHOD_1_2_ACTIVE(fnName, target, activeExpr, A0, A1, listTag)                  \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 2, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            m_hasReturnValue = false;                                                              \
            target(argument0);                                                                    \
        }                                                                                          \
        else if (m_argCount == 2)                                                                  \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1);                                          \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Advertises a return type while discarding the result (ELF hostServer 0x8576B10).
#define BF2_CONSOLE_METHOD_1_2_DISCARD_ACTIVE(fnName, target, RET, activeExpr, A0, A1, listTag)                  \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 2, #RET, false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            m_hasReturnValue = false;                                                              \
            target(argument0);                                                                    \
        }                                                                                          \
        else if (m_argCount == 2)                                                                  \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1);                                          \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a void command accepting two or three arguments. The short form uses the target's C++ default argument.
#define BF2_CONSOLE_METHOD_2_3(fnName, target, A0, A1, A2, listTag)                                \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 3, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 2)              /* 0x8523EC5: the two-arg arm, default fills arg 3 */    \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1);                                                         \
        }                                                                                          \
        else if (m_argCount == 3)         /* 0x8523F35: the parsed third argument */              \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            const A2 argument2 = BF2_CC_ARG(A2, 2);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1, argument2);                                              \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// The active-target twin of family 2. Its execution shape is identical; only isObjectActive is
// recovered from a live target test, as it is for generated object-template bindings.
#define BF2_CONSOLE_METHOD_2_3_ACTIVE(fnName, target, activeExpr, A0, A1, A2, listTag)              \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 3, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 2)                                                                       \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1);                                          \
        }                                                                                          \
        else if (m_argCount == 3)                                                                  \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            const A2 argument2 = BF2_CC_ARG(A2, 2);        \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1, argument2);                       \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Gated method with two or three arguments and a return value on both arms.
// A2DEFAULT supplies the missing third argument. Upstream lookup must honor activeExpr because
// the executor trusts its receiver without another null check.
#define BF2_CONSOLE_METHOD_2_3_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, A2, A2DEFAULT, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 2, 3, #RET, true) \
        m_argTypes[0] = #A0; \
        m_argTypes[1] = #A1; \
        m_argTypes[2] = #A2; \
    BF2_CC_TAIL(3, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount != 2 && m_argCount != 3) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        if (m_argCount == 3) { \
            const A2 argument2 = BF2_CC_ARG(A2, 2); \
            m_hasReturnValue = true; \
            m_returnValue = target(argument0, argument1, argument2); \
        } else { \
            m_hasReturnValue = true; \
            m_returnValue = target(argument0, argument1, (A2DEFAULT)); \
        } \
    } \
    void setArgFromString(int index, const std::string& value) { \
        BF2_CC_CONVERT(A0, 1) \
        BF2_CC_CONVERT(A1, 2) \
        BF2_CC_CONVERT(A2, 3) \
    } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Registers a three-argument void command with a receiver-availability check.
#define BF2_CONSOLE_METHOD_3(fnName, target, activeExpr, A0, A1, A2, listTag)                      \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 3, 3, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 3) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        const A2 argument2 = BF2_CC_ARG(A2, 2);                                                   \
        m_hasReturnValue = false;                                                                  \
        target(argument0, argument1, argument2);                           \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a command with three required and one optional argument, a typed result and an
// availability check. A3DEFAULT supplies the missing fourth argument; other argument counts do
// not invoke the target.
#define BF2_CONSOLE_METHOD_3_4_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, A2, A3, A3DEFAULT, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 3, 4, #RET, true) \
        m_argTypes[0] = #A0; \
        m_argTypes[1] = #A1; \
        m_argTypes[2] = #A2; \
        m_argTypes[3] = #A3; \
    BF2_CC_TAIL(4, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount != 3 && m_argCount != 4) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        const A2 argument2 = BF2_CC_ARG(A2, 2); \
        if (m_argCount == 4) { \
            const A3 argument3 = BF2_CC_ARG(A3, 3); \
            m_hasReturnValue = true; \
            m_returnValue = target(argument0, argument1, argument2, argument3); \
        } else { \
            m_hasReturnValue = true; \
            m_returnValue = target(argument0, argument1, argument2, (A3DEFAULT)); \
        } \
    } \
    void setArgFromString(int index, const std::string& value) { \
        BF2_CC_CONVERT(A0, 1) \
        BF2_CC_CONVERT(A1, 2) \
        BF2_CC_CONVERT(A2, 3) \
        BF2_CC_CONVERT(A3, 4) \
    } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Registers a four-argument void command with a receiver-availability check.
// Type names select converted values or raw string arguments.
#define BF2_CONSOLE_METHOD_4(fnName, target, activeExpr, A0, A1, A2, A3, listTag)            \
namespace {                                                                                  \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                \
{                                                                                            \
    BF2_CC_HEAD(fnName, 0, 4, 4, "void", false)                                               \
            m_argTypes[0] = #A0;                                                             \
            m_argTypes[1] = #A1;                                                             \
            m_argTypes[2] = #A2;                                                             \
            m_argTypes[3] = #A3;                                                             \
    BF2_CC_TAIL(4, listTag)                                                                  \
    virtual bool isObjectActive() const { return (activeExpr); }                             \
    virtual void executeObjectMethod()                                                       \
    {                                                                                        \
        if (m_argCount != 4) return;                                                         \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        const A2 argument2 = BF2_CC_ARG(A2, 2);                                                   \
        const A3 argument3 = BF2_CC_ARG(A3, 3);                                                   \
        m_hasReturnValue = false;                                                            \
        target(argument0, argument1, argument2, argument3);  \
    }                                                                                        \
    virtual void setArgFromString(int index, const std::string& value)                       \
    {                                                                                        \
        BF2_CC_CONVERT(A0, 1)                                                                \
        BF2_CC_CONVERT(A1, 2)                                                                \
        BF2_CC_CONVERT(A2, 3)                                                                \
        BF2_CC_CONVERT(A3, 4)                                                                \
    }                                                                                        \
    BF2_CC_NO_RETURN_AS_STRING                                                               \
    BF2_CC_COMMON_HOOKS                                                                      \
};                                                                                           \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                          \
}

// Registers a five-argument void command with a receiver-availability check.
#define BF2_CONSOLE_METHOD_5(fnName, target, activeExpr, A0, A1, A2, A3, A4, listTag)        \
namespace {                                                                                  \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                \
{                                                                                            \
    BF2_CC_HEAD(fnName, 0, 5, 5, "void", false)                                               \
            m_argTypes[0] = #A0;                                                             \
            m_argTypes[1] = #A1;                                                             \
            m_argTypes[2] = #A2;                                                             \
            m_argTypes[3] = #A3;                                                             \
            m_argTypes[4] = #A4;                                                             \
    BF2_CC_TAIL(5, listTag)                                                                  \
    virtual bool isObjectActive() const { return (activeExpr); }                             \
    virtual void executeObjectMethod()                                                       \
    {                                                                                        \
        if (m_argCount != 5) return;                                                         \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        const A2 argument2 = BF2_CC_ARG(A2, 2);                                                   \
        const A3 argument3 = BF2_CC_ARG(A3, 3);                                                   \
        const A4 argument4 = BF2_CC_ARG(A4, 4);                                                   \
        m_hasReturnValue = false;                                                            \
        target(argument0, argument1, argument2, argument3,   \
               argument4);                                                                        \
    }                                                                                        \
    virtual void setArgFromString(int index, const std::string& value)                       \
    {                                                                                        \
        BF2_CC_CONVERT(A0, 1)                                                                \
        BF2_CC_CONVERT(A1, 2)                                                                \
        BF2_CC_CONVERT(A2, 3)                                                                \
        BF2_CC_CONVERT(A3, 4)                                                                \
        BF2_CC_CONVERT(A4, 5)                                                                \
    }                                                                                        \
    BF2_CC_NO_RETURN_AS_STRING                                                               \
    BF2_CC_COMMON_HOOKS                                                                      \
};                                                                                           \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                          \
}

// Registers a two-argument command with a typed result, formatted through an output stream.
// Pointer results use the host standard library's pointer formatting.
#define BF2_CONSOLE_METHOD_2_RET(fnName, target, RET, A0, A1, listTag)                             \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 2, #RET, false)                                                       \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 2) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        m_hasReturnValue = true;                                                                   \
        m_returnValue = target(argument0, argument1);                              \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers commands with typed results and receiver-availability checks.
#define BF2_CONSOLE_METHOD_1_RET_ACTIVE(fnName, target, RET, activeExpr, A0, listTag)              \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 1, #RET, true)                                                       \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 1) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        m_hasReturnValue = true;                                                                   \
        m_returnValue = target(argument0);                                                        \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a command accepting zero or one argument with a typed result and an availability check.
// The executor supplies the receiver itself: with no argument it evaluates argZeroExpr (the active
// template/object) exactly as the shipped executor reads objectTemplateManager/objectManager; with
// one it passes the parsed proxy's pointer, which stays null for an unknown name. The file-static
// generated methods (ObjectTemplate.type/printScript, Object.listObjectsOfTemplate) carry
// m_isDynamic=false.
#define BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(fnName, target, RET, activeExpr, A0, argZeroExpr, listTag) \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 0, 1, #RET, false)                                                      \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 0)                                                                       \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argZeroExpr);                                                   \
        }                                                                                          \
        else if (m_argCount == 1)                                                                  \
        {                                                                                          \
            auto* argument0 = BF2_CC_ARG(A0, 0).ptr;                                              \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argument0);                                                    \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// File-static commands with discarded results retain their advertised return type.
// ELF Object.deleteAll 0x088040F0 and Editor.saveTemplateToFile 0x08812E60 publish no value.
#define BF2_CONSOLE_METHOD_0_DISCARD_STATIC_ACTIVE(fnName, target, RET, activeExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 0, 0, #RET, false) \
    BF2_CC_TAIL(0, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount != 0) return; \
        m_hasReturnValue = false; target(); \
    } \
    void setArgFromString(int, const std::string&) {} \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

#define BF2_CONSOLE_METHOD_2_DISCARD_STATIC_ACTIVE(fnName, target, RET, activeExpr, A0, A1, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 2, 2, #RET, false) \
            m_argTypes[0] = #A0; m_argTypes[1] = #A1; \
    BF2_CC_TAIL(2, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount != 2) return; \
        const A0 argument0 = BF2_CC_ARG(A0, 0); \
        const A1 argument1 = BF2_CC_ARG(A1, 1); \
        m_hasReturnValue = false; target(argument0, argument1); \
    } \
    void setArgFromString(int index, const std::string& value) { \
        BF2_CC_CONVERT(A0, 1) BF2_CC_CONVERT(A1, 2) \
    } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Optional object/template proxies select the active cursor when omitted (ELF 0x08809200).
// Editor.setActiveObject 0x0880FA10 advertises a proxy but discards its receiver's result.
#define BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(fnName, target, RET, activeExpr, A0, argZeroExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 0, 1, #RET, false) \
            m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount == 0) { m_hasReturnValue = false; target(argZeroExpr); } \
        else if (m_argCount == 1) { \
            auto* argument0 = BF2_CC_ARG(A0, 0).ptr; \
            m_hasReturnValue = false; target(argument0); \
        } \
    } \
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// File-static optional value command; ELF Editor.setActiveLayer 0x08816080 defaults to main.
#define BF2_CONSOLE_METHOD_0_1_STATIC_VALUE(fnName, target, activeExpr, A0, defaultExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 0, 1, "void", false) \
            m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount == 0) { m_hasReturnValue = false; target(defaultExpr); } \
        else if (m_argCount == 1) { \
            const A0 argument = BF2_CC_ARG(A0, 0); \
            m_hasReturnValue = false; target(argument); \
        } \
    } \
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// File-static one-argument result, including the copied Vec3 of ELF 0x088078D0.
#define BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE(fnName, target, RET, activeExpr, A0, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(fnName, 0, 1, 1, #RET, false) \
            m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() { \
        if (m_argCount != 1) return; \
        const A0 argument = BF2_CC_ARG(A0, 0); \
        m_hasReturnValue = true; m_returnValue = target(argument); \
    } \
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Returning dynamic command with an optional value argument. The target provides both overloads.
#define BF2_CONSOLE_METHOD_0_1_RET_ACTIVE(fnName, target, RET, activeExpr, A0, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 0, 1, #RET, true) \
            m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount == 0) \
        { \
            m_hasReturnValue = true; \
            m_returnValue = target(); \
        } \
        else if (m_argCount == 1) \
        { \
            const A0 argument = BF2_CC_ARG(A0, 0); \
            m_hasReturnValue = true; \
            m_returnValue = target(argument); \
        } \
    } \
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Static set/get property; unlike instance properties it is not marked dynamic.
#define BF2_CONSOLE_PROPERTY_STATIC(fnName, T, getExpr, setCall, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, false) \
            m_argTypes[0] = #T; \
    BF2_CC_TAIL(1, listTag) \
    virtual bool isObjectActive() const { return true; } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount == 1) \
        { \
            const T argument = BF2_CC_ARG(T, 0); \
            m_hasReturnValue = false; \
            setCall(argument); \
        } \
        else if (m_argCount == 0) \
        { \
            m_hasReturnValue = true; \
            m_returnValue = (getExpr); \
        } \
    } \
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(T, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    T m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Registers a returning command accepting one or two arguments. The target supplies the status text.
#define BF2_CONSOLE_METHOD_1_2_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, listTag)         \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 1, 2, #RET, true)                                                       \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argument0);                                                    \
        }                                                                                          \
        else if (m_argCount == 2)                                                                  \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argument0, argument1);                          \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#define BF2_CONSOLE_METHOD_2_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, listTag)          \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 2, 2, #RET, true)                                                       \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 2) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        m_hasReturnValue = true;                                                                   \
        m_returnValue = target(argument0, argument1);                              \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a command with three required and two optional arguments, a typed result and an availability check.
// The macro supplies omitted defaults; other argument counts do not invoke the target.
#define BF2_CONSOLE_METHOD_3_5_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, A2, A3, A4, A3DEFAULT, A4DEFAULT, listTag) \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 3, 5, #RET, true)                                                       \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
            m_argTypes[3] = #A3;                                                                   \
            m_argTypes[4] = #A4;                                                                   \
    BF2_CC_TAIL(5, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 3)              /* 0x853A1xx: both optional arguments defaulted */       \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            const A2 argument2 = BF2_CC_ARG(A2, 2);        \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argument0, argument1, argument2,        \
                                   (A3DEFAULT), (A4DEFAULT));                                      \
        }                                                                                          \
        else if (m_argCount == 4)         /* the fifth defaulted */                                \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            const A2 argument2 = BF2_CC_ARG(A2, 2);        \
            const A3 argument3 = BF2_CC_ARG(A3, 3);        \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argument0, argument1, argument2,        \
                                   argument3, (A4DEFAULT));                                       \
        }                                                                                          \
        else if (m_argCount == 5)         /* everything parsed */                                  \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);        \
            const A1 argument1 = BF2_CC_ARG(A1, 1);        \
            const A2 argument2 = BF2_CC_ARG(A2, 2);        \
            const A3 argument3 = BF2_CC_ARG(A3, 3);        \
            const A4 argument4 = BF2_CC_ARG(A4, 4);        \
            m_hasReturnValue = true;                                                               \
            m_returnValue = target(argument0, argument1, argument2,        \
                                   argument3, argument4);                          \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
        BF2_CC_CONVERT(A3, 4)                                                                      \
        BF2_CC_CONVERT(A4, 5)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Static optional value argument with a result (ELF ConsoleClass439 0x87F7D40).
// The proxy variant above unwraps .ptr; this form passes the parsed value itself.
#define BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(fnName, target, RET, activeExpr, A0, defaultExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 0, 0, 1, #RET, false) \
            m_argTypes[0] = #A0; \
    BF2_CC_TAIL(1, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount == 0) \
        { \
            m_hasReturnValue = true; \
            m_returnValue = target(defaultExpr); \
        } \
        else if (m_argCount == 1) \
        { \
            const A0 argument = BF2_CC_ARG(A0, 0); \
            m_hasReturnValue = true; \
            m_returnValue = target(argument); \
        } \
    } \
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(A0, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    RET m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Read-only dynamic property (ELF ConsoleClass442 0x87F8E70; BF2.exe 0x7153C1).
// Unlike a zero-argument method, its console kind is 2.
#define BF2_CONSOLE_PROPERTY_READONLY(fnName, T, activeExpr, getExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 2, 0, 0, #T, true) \
    BF2_CC_TAIL(0, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount != 0) return; \
        m_hasReturnValue = true; \
        m_returnValue = (getExpr); \
    } \
    virtual void setArgFromString(int, const std::string&) {} \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    T m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// [CHOSEN, not recovered] The same two shapes, a read-only property and a command without arguments, for a console
// spelling that is not a legal C++ identifier.
#define BF2_CONSOLE_PROPERTY_READONLY_NAMED(fnNameLiteral, T, activeExpr, getExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 2, 0, 0, #T, true) \
    BF2_CC_TAIL(0, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount != 0) return; \
        m_hasReturnValue = true; \
        m_returnValue = (getExpr); \
    } \
    virtual void setArgFromString(int, const std::string&) {} \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    T m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}
#define BF2_CONSOLE_METHOD_0_NAMED(fnNameLiteral, target, activeExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 0, 0, 0, "void", false) \
    BF2_CC_TAIL(0, listTag) \
    virtual bool isObjectActive() const { return (activeExpr); } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount != 0) return; \
        m_hasReturnValue = false; \
        target(); \
    } \
    virtual void setArgFromString(int, const std::string&) {} \
    BF2_CC_NO_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Informational bounds with no clamping (ELF ConsoleClass248 0x87E80B0/0x87E85E0).
// The bound and delta types match the property, including vector properties.
#define BF2_CONSOLE_PROPERTY_RANGE_INFO(fnName, T, objExpr, setFn, getFn, minExpr, maxExpr, deltaExpr, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true) \
            m_argTypes[0] = #T; \
    BF2_CC_TAIL(1, listTag) \
    virtual bool isObjectActive() const { return (objExpr) != 0; } \
    virtual void executeObjectMethod() \
    { \
        if (m_argCount == 0) \
        { \
            m_hasReturnValue = true; \
            m_returnValue = (objExpr)->getFn(); \
        } \
        else if (m_argCount == 1) \
        { \
            const T argument = BF2_CC_ARG(T, 0); \
            m_hasReturnValue = false; \
            (objExpr)->setFn(argument); \
        } \
    } \
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(T, 1) } \
    BF2_CC_RETURN_AS_STRING \
    virtual bool objectHasRange() const { return true; } \
    virtual std::pair<const void*, const void*> getObjectRange() const \
    { \
        m_rangeMin = (minExpr); m_rangeMax = (maxExpr); \
        return std::pair<const void*, const void*>(&m_rangeMin, &m_rangeMax); \
    } \
    virtual std::pair<std::string, std::string> getObjectRangeAsString() const \
    { \
        m_rangeMin = (minExpr); m_rangeMax = (maxExpr); \
        std::ostringstream lo, hi; lo << m_rangeMin; hi << m_rangeMax; \
        return std::make_pair(lo.str(), hi.str()); \
    } \
    virtual std::string getObjectDeltaAsString() const \
    { std::ostringstream text; text << (deltaExpr); return text.str(); } \
    virtual void checkObjectRange(bool) {} \
private: \
    T m_returnValue; \
    mutable T m_rangeMin, m_rangeMax; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Set/get property: one argument calls the setter without a result; zero calls the getter.
// objExpr selects the receiver. Upstream lookup checks availability; execution does not recheck it.
#define BF2_CONSOLE_PROPERTY(fnName, T, objExpr, setFn, getFn, listTag)                            \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (objExpr) != 0; }                                 \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)              /* SET */                                                \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            (objExpr)->setFn(argument0);                                                          \
        }                                                                                          \
        else if (m_argCount == 0)         /* GET */                                                \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (objExpr)->getFn();                                                    \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    T m_returnValue;   /* +0xA2/+0xA4 in the originals - after the base, padding decides */        \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a property using explicit getter and setter expressions.
#define BF2_CONSOLE_PROPERTY_FN(fnName, T, activeExpr, getExpr, setCall, listTag)                  \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)              /* SET */                                                \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
        else if (m_argCount == 0)         /* GET */                                                \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (getExpr);                                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    T m_returnValue;                                                                               \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Copies the property argument before publishing SET state or selecting its receiver.
// Use when the executor owns a snapshot across receiver queries and setter callbacks.
#define BF2_CONSOLE_PROPERTY_FN_VALUE(fnName, T, activeExpr, getExpr, setCall, listTag)           \
namespace {                                                                                     \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                     \
{                                                                                               \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                      \
            m_argTypes[0] = #T;                                                                 \
    BF2_CC_TAIL(1, listTag)                                                                     \
    virtual bool isObjectActive() const { return (activeExpr); }                                \
    virtual void executeObjectMethod()                                                          \
    {                                                                                           \
        if (m_argCount == 1)                                                                    \
        {                                                                                       \
            const T argument = BF2_CC_ARG(T, 0);                                                \
            m_hasReturnValue = false;                                                           \
            setCall(argument);                                                                  \
        }                                                                                       \
        else if (m_argCount == 0)                                                               \
        {                                                                                       \
            m_hasReturnValue = true;                                                            \
            m_returnValue = (getExpr);                                                          \
        }                                                                                       \
    }                                                                                           \
    virtual void setArgFromString(int index, const std::string& value)                          \
    { BF2_CC_CONVERT(T, 1) }                                                                    \
    BF2_CC_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                         \
private:                                                                                        \
    T m_returnValue;                                                                            \
};                                                                                              \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                             \
}

// A property whose console spelling is not a legal C++ identifier. Its generated body is the
// same as BF2_CONSOLE_PROPERTY_FN; only the constructor takes an explicit string literal.
#define BF2_CONSOLE_PROPERTY_FN_NAMED(fnNameLiteral, T, activeExpr, getExpr, setCall, listTag)     \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 1, 0, 1, #T, true)                                            \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
        else if (m_argCount == 0)                                                                  \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (getExpr);                                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                       \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    T m_returnValue;                                                                               \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// A ranged enum property. PE proves the return member at +0xA4 and the two mutable int range
// members immediately after it at +0xA8/+0xAC for both recovered exemplars.
#define BF2_CONSOLE_PROPERTY_FN_RANGED(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, listTag) \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
        else if (m_argCount == 0)                                                                  \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (getExpr);                                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                       \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_RANGED_HOOKS(T, minValue, maxValue)                                                     \
private:                                                                                           \
    T m_returnValue;                                                                               \
    mutable int m_rangeMin;                                                                        \
    mutable int m_rangeMax;                                                                        \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// ELF 0x85BE430/0x85EAC50/0x8614A10 use ordered float comparisons: NaN is retained.
#define BF2_CC_FLOAT_RANGED_HOOKS(T, minValue, maxValue)                                                 \
    virtual bool objectHasRange() const { return true; }                                           \
    virtual std::pair<const void*, const void*> getObjectRange() const                             \
    {                                                                                              \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        return std::pair<const void*, const void*>(&m_rangeMin, &m_rangeMax);                      \
    }                                                                                              \
    virtual std::pair<std::string, std::string> getObjectRangeAsString() const                     \
    {                                                                                              \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        std::ostringstream minText;                                                                \
        std::ostringstream maxText;                                                                \
        minText << m_rangeMin;                                                                     \
        maxText << m_rangeMax;                                                                     \
        return std::pair<std::string, std::string>(minText.str(), maxText.str());                  \
    }                                                                                              \
    virtual void checkObjectRange(bool clamp)                                                     \
    {                                                                                              \
        if (m_argCount < 1)                                                                        \
            return;                                                                                \
        T& value = BF2_CC_ARG(T, 0);                                                               \
        const float numeric = value;                                               \
        if (clamp && numeric < (minValue))                                                         \
            value = static_cast<T>(minValue);                                                      \
        else if (clamp && numeric > (maxValue))                                                    \
            value = static_cast<T>(maxValue);                                                      \
    }

#define BF2_CONSOLE_PROPERTY_FN_RANGED_FLOAT(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, listTag) \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
        else if (m_argCount == 0)                                                                  \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (getExpr);                                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                       \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_FLOAT_RANGED_HOOKS(T, minValue, maxValue)                                                     \
private:                                                                                           \
    T m_returnValue;                                                                               \
    mutable float m_rangeMin;                                                                        \
    mutable float m_rangeMax;                                                                        \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Ranges are numeric even when values use enum token formatters.
#define BF2_CONSOLE_PROPERTY_RANGED(fnName, T, objExpr, setFn, getFn, minValue, maxValue, listTag) \
    BF2_CONSOLE_PROPERTY_FN_RANGED(fnName, T, (objExpr) != 0, (objExpr)->getFn(), (objExpr)->setFn, minValue, maxValue, listTag)

#define BF2_CONSOLE_FIELD_RANGED(fnName, T, objExpr, member, minValue, maxValue, listTag) \
    BF2_CONSOLE_PROPERTY_FN_RANGED(fnName, T, (objExpr) != 0, (objExpr)->member, ([&](T value) { (objExpr)->member = value; }), minValue, maxValue, listTag)

// Publishes bounds in the property's own type, preserving fractional limits.
// Bounds clamp only when requested; delta is formatted in the property's own type.
#define BF2_CC_RANGED_HOOKS_IMPL_T(T, minValue, maxValue, deltaValue, preserveUnordered)             \
    virtual bool objectHasRange() const { return true; }                                           \
    virtual std::pair<const void*, const void*> getObjectRange() const                             \
    {                                                                                              \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        return std::pair<const void*, const void*>(&m_rangeMin, &m_rangeMax);                      \
    }                                                                                              \
    virtual std::string getObjectDeltaAsString() const                                            \
    {                                                                                              \
        std::ostringstream text;                                                                  \
        text << static_cast<T>(deltaValue);                                                       \
        return text.str();                                                                        \
    }                                                                                              \
    virtual std::pair<std::string, std::string> getObjectRangeAsString() const                     \
    {                                                                                              \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        std::ostringstream minText;                                                                \
        std::ostringstream maxText;                                                                \
        minText << m_rangeMin;                                                                     \
        maxText << m_rangeMax;                                                                     \
        return std::pair<std::string, std::string>(minText.str(), maxText.str());                  \
    }                                                                                              \
    virtual void checkObjectRange(bool clamp)                                                     \
    {                                                                                              \
        if (m_argCount < 1)                                                                        \
            return;                                                                                \
        m_rangeMin = (minValue);                                                                   \
        m_rangeMax = (maxValue);                                                                   \
        T& value = BF2_CC_ARG(T, 0);                                                               \
        if (value >= m_rangeMin)                                                                   \
        {                                                                                          \
            if (value > m_rangeMax && clamp)                                                       \
                value = m_rangeMax;                                                                \
        }                                                                                          \
        else if (clamp && (!(preserveUnordered) || value < m_rangeMin))                             \
            value = m_rangeMin;                                                                    \
    }

#define BF2_CC_RANGED_HOOKS_T(T, minValue, maxValue, deltaValue) \
    BF2_CC_RANGED_HOOKS_IMPL_T(T, minValue, maxValue, deltaValue, false)

// Unordered floating-point values satisfy neither out-of-range comparison.
#define BF2_CC_RANGED_HOOKS_ORDERED_T(T, minValue, maxValue, deltaValue) \
    BF2_CC_RANGED_HOOKS_IMPL_T(T, minValue, maxValue, deltaValue, true)

#define BF2_CONSOLE_PROPERTY_FN_RANGED_T(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, deltaValue, listTag) \
    BF2_CC_PROPERTY_FN_RANGED_IMPL_T(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, deltaValue, listTag, BF2_CC_RANGED_HOOKS_T)

#define BF2_CONSOLE_PROPERTY_FN_RANGED_ORDERED_T(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, deltaValue, listTag) \
    BF2_CC_PROPERTY_FN_RANGED_IMPL_T(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, deltaValue, listTag, BF2_CC_RANGED_HOOKS_ORDERED_T)

#define BF2_CC_PROPERTY_FN_RANGED_IMPL_T(fnName, T, activeExpr, getExpr, setCall, minValue, maxValue, deltaValue, listTag, rangeHooks) \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
        else if (m_argCount == 0)                                                                  \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (getExpr);                                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                       \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    rangeHooks(T, minValue, maxValue, deltaValue)                                                  \
private:                                                                                           \
    T m_returnValue;                                                                               \
    mutable T m_rangeMin;                                                                          \
    mutable T m_rangeMax;                                                                          \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a write-only property. A zero-argument read leaves the existing return-value state unchanged.
#define BF2_CONSOLE_PROPERTY_SETONLY(fnName, T, activeExpr, setCall, listTag)                      \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)              /* SET - the only arm, as shipped */                     \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    T m_returnValue;                                                                               \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers a write-only property that requires exactly one argument (type 3).
#define BF2_CONSOLE_PROPERTY_SETONLY_REQUIRED(fnName, T, activeExpr, setCall, listTag)             \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 3, 1, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)                                                                       \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            setCall(argument0);                                                                   \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    T m_returnValue;                                                                               \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Captures a required write-only property's input before clearing its result flag.
#define BF2_CONSOLE_PROPERTY_SETONLY_REQUIRED_VALUE(fnName, T, activeExpr, setCall, listTag) \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(fnName, 3, 1, 1, #T, true) \
        m_argTypes[0] = #T; \
    BF2_CC_TAIL(1, listTag) \
    bool isObjectActive() const { return (activeExpr); } \
    void executeObjectMethod() \
    { \
        if (m_argCount != 1) return; \
        const T argument = BF2_CC_ARG(T, 0); \
        m_hasReturnValue = false; \
        setCall(argument); \
    } \
    void setArgFromString(int index, const std::string& value) \
    { BF2_CC_CONVERT(T, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    T m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// Registers a property backed directly by a member rather than accessor methods.
#define BF2_CONSOLE_FIELD(fnName, T, objExpr, member, listTag)                                     \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                                         \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (objExpr) != 0; }                                 \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)              /* SET - the inlined field write */                      \
        {                                                                                          \
            const T argument0 = BF2_CC_ARG(T, 0);                                                 \
            m_hasReturnValue = false;                                                              \
            (objExpr)->member = argument0;                                                        \
        }                                                                                          \
        else if (m_argCount == 0)         /* GET - the inlined field read */                       \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            m_returnValue = (objExpr)->member;                                                     \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    T m_returnValue;                                                                               \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Method-shaped get/set binding with a string reply on both arms.
// The setter returns status (empty means success); the getter formats its value in the executor.
// activeExpr must guard unavailable receivers before execution.
#define BF2_CONSOLE_GETSET_1(fnName, A0, activeExpr, getExpr, setCall, listTag)                    \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 0, 1, "std::string", true)                                              \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 1)              /* SET - the status string is the reply */               \
        {                                                                                          \
            const A0 argument = BF2_CC_ARG(A0, 0);                                            \
            m_hasReturnValue = true;                                                               \
            m_returnValue = setCall(argument);                                            \
        }                                                                                          \
        else if (m_argCount == 0)         /* GET - format the live value here */                   \
        {                                                                                          \
            m_hasReturnValue = true;                                                               \
            std::ostringstream out;                                                                \
            out << (getExpr);                                                                      \
            m_returnValue = out.str();                                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    std::string m_returnValue;                                                                     \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

} // namespace hfe
} // namespace dice


// Registers a three-argument command with a typed result and availability check.
#define BF2_CONSOLE_METHOD_3_RET_ACTIVE(fnName, target, RET, activeExpr, A0, A1, A2, listTag)      \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 3, 3, #RET, false)                                                       \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 3) return;                                                               \
        const A0 argument0 = BF2_CC_ARG(A0, 0);                                                   \
        const A1 argument1 = BF2_CC_ARG(A1, 1);                                                   \
        const A2 argument2 = BF2_CC_ARG(A2, 2);                                                   \
        m_hasReturnValue = true;                                                                   \
        m_returnValue = target(argument0, argument1, argument2);           \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    RET m_returnValue;                                                                             \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// Registers void commands with one optional trailing argument and a receiver-availability check.
// The macro supplies the omitted argument explicitly; activeExpr must protect any required receiver.
#define BF2_CONSOLE_METHOD_4_5_ACTIVE(fnName, target, activeExpr, A0, A1, A2, A3, A4, A4DEFAULT, listTag)\
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 4, 5, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
            m_argTypes[3] = #A3;                                                                   \
            m_argTypes[4] = #A4;                                                                   \
    BF2_CC_TAIL(5, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 4)              /* the trailing argument is defaulted */                \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            const A2 argument2 = BF2_CC_ARG(A2, 2);                                               \
            const A3 argument3 = BF2_CC_ARG(A3, 3);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1, argument2, argument3,                                    \
                   (A4DEFAULT));                                                                   \
        }                                                                                          \
        else if (m_argCount == 5)         /* the parsed trailing argument */                      \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            const A2 argument2 = BF2_CC_ARG(A2, 2);                                               \
            const A3 argument3 = BF2_CC_ARG(A3, 3);                                               \
            const A4 argument4 = BF2_CC_ARG(A4, 4);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1, argument2, argument3,                                    \
                   argument4);                                                                    \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
        BF2_CC_CONVERT(A3, 4)                                                                      \
        BF2_CC_CONVERT(A4, 5)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#define BF2_CONSOLE_METHOD_5_6_ACTIVE(fnName, target, activeExpr, A0, A1, A2, A3, A4, A5, A5DEFAULT, listTag)\
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 5, 6, "void", false)                                                     \
            m_argTypes[0] = #A0;                                                                   \
            m_argTypes[1] = #A1;                                                                   \
            m_argTypes[2] = #A2;                                                                   \
            m_argTypes[3] = #A3;                                                                   \
            m_argTypes[4] = #A4;                                                                   \
            m_argTypes[5] = #A5;                                                                   \
    BF2_CC_TAIL(6, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 5)              /* the trailing argument is defaulted */                \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            const A2 argument2 = BF2_CC_ARG(A2, 2);                                               \
            const A3 argument3 = BF2_CC_ARG(A3, 3);                                               \
            const A4 argument4 = BF2_CC_ARG(A4, 4);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1, argument2, argument3,                                    \
                   argument4, (A5DEFAULT));                                                       \
        }                                                                                          \
        else if (m_argCount == 6)         /* the parsed trailing argument */                      \
        {                                                                                          \
            const A0 argument0 = BF2_CC_ARG(A0, 0);                                               \
            const A1 argument1 = BF2_CC_ARG(A1, 1);                                               \
            const A2 argument2 = BF2_CC_ARG(A2, 2);                                               \
            const A3 argument3 = BF2_CC_ARG(A3, 3);                                               \
            const A4 argument4 = BF2_CC_ARG(A4, 4);                                               \
            const A5 argument5 = BF2_CC_ARG(A5, 5);                                               \
            m_hasReturnValue = false;                                                              \
            target(argument0, argument1, argument2, argument3,                                    \
                   argument4, argument5);                                                         \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
        BF2_CC_CONVERT(A3, 4)                                                                      \
        BF2_CC_CONVERT(A4, 5)                                                                      \
        BF2_CC_CONVERT(A5, 6)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

#endif // CORE_CONSOLEOBJECTMACRO_H

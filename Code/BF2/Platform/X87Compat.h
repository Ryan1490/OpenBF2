// [CHOSEN, not recovered] Shared numeric policy for native x87 expression arms.
#ifndef BF2_PLATFORM_X87COMPAT_H
#define BF2_PLATFORM_X87COMPAT_H
#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <limits>
#if defined(_MSC_VER) && defined(_M_X64)
#include <emmintrin.h>
#endif
#if DEDICATED && !defined(_MSC_VER)
#include "X87Transcendental.h"
#endif
// [CHOSEN, not recovered] Native numeric selection follows issue #36 and the owner's
// client precision decision: every client (DEDICATED=0) except MSVC x86,
// uses binary32 arithmetic (BF2X87_CLIENT_FLOAT). Retail's main thread
// runs the x87 at 24-bit precision control. BF2.exe's only _controlfp call is the CRT startup
// _controlfp(_PC_53, _MCW_PC) (0x83DBBC), and the client creates its D3D9 device with behaviour
// flags 0x50, without D3DCREATE_FPU_PRESERVE (TerrainDraw.cpp), so Direct3D leaves single
// precision in the control word: from then on every arithmetic result of the thread that runs
// rendering, game logic, collisions, the local host and the menus is rounded to 24 bits. Loads of
// int32, int64, float and double are still exact; only the exponent range of the intermediates
// differs from binary32. The retail RendDX9Math replay matches 280/280 cases with binary32,
// versus 107/280 with native extended intermediates. Software ExtendedFloat also cost hundreds
// of milliseconds on the first bullet impacts on Apple silicon (kr4uzi/OpenBF2 issue #39).
//
// Dedicated servers and the AI library (DEDICATED=1) keep extended arithmetic: native x87
// long double when LDBL_MANT_DIG == 64 (BF2X87_NATIVE_EXTENDED), software ExtendedFloat
// otherwise (BF2X87_SOFT_EXTENDED). Apple ARM64 has binary64 long double; Linux AArch64 has
// binary128, which retains bits x87 discards. BF2X87_CLIENT_EXACT_EXTENDED opts a client into
// that same extended selection. BF2_TEST_SOFT_EXTENDED forces software extended, and
// BF2_TEST_CLIENT_FLOAT forces binary32 on any host. MSVC x64 clients use this same
// binary32 arm. MSVC x86 keeps inline x87 at the active control-word precision, including
// the client add/sub/mul/div/root adapters. Its binary64 long double is a carrier for their
// rounded results; direct C++ expressions outside those adapters retain their legacy behavior.
// MSVC dedicated/AI and explicit extended opt-in retain binary64 long double (MSVC has
// no extended long double); their selection is unchanged. Software extended is unsupported
// on plain MSVC. Explicit extended opt-in must also leave BF2_NATIVE_X87 undefined there.
#if defined(_MSC_VER) && !defined(__clang__) && defined(BF2_TEST_SOFT_EXTENDED)
#error "BF2_TEST_SOFT_EXTENDED requires unsigned __int128 and compiler builtins unavailable on MSVC"
#endif
#if defined(_MSC_VER) && !defined(_M_IX86) && defined(DEDICATED) && !DEDICATED \
    && defined(BF2X87_CLIENT_EXACT_EXTENDED) && defined(BF2_NATIVE_X87)
#error "MSVC extended opt-in must not enable BF2_NATIVE_X87 portable adapters"
#endif
#if !defined(_MSC_VER) && defined(LDBL_MANT_DIG) && LDBL_MANT_DIG == 64 \
    && !defined(BF2_TEST_SOFT_EXTENDED) && !defined(BF2_TEST_CLIENT_FLOAT) \
    && (!defined(DEDICATED) || DEDICATED != 0 || defined(BF2X87_CLIENT_EXACT_EXTENDED))
#define BF2X87_NATIVE_EXTENDED 1
#endif
#if defined(BF2_TEST_CLIENT_FLOAT) \
    || ((!defined(_MSC_VER) || !defined(_M_IX86)) && !defined(BF2_TEST_SOFT_EXTENDED) \
        && !defined(BF2X87_CLIENT_EXACT_EXTENDED) && defined(DEDICATED) && DEDICATED == 0)
#define BF2X87_CLIENT_FLOAT 1
#elif (defined(__APPLE__) && defined(__aarch64__)) || defined(BF2_TEST_SOFT_EXTENDED) \
    || (defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ != 64)
#define BF2X87_SOFT_EXTENDED 1
#include "ExtendedFloat.h"
#endif
// [CHOSEN, not recovered] Every numeric TU must see both halves of the client policy.
// BuildConfig.h is force-included by engine builds; standalone tools must do the same.
#if defined(_MSC_VER) && !defined(_M_IX86) && defined(DEDICATED) && !DEDICATED \
    && !defined(BF2X87_CLIENT_EXACT_EXTENDED) && !defined(BF2_TEST_SOFT_EXTENDED) \
    && (!defined(BF2X87_CLIENT_FLOAT) || !defined(BF2_NATIVE_X87))
#error "MSVC native clients require BF2X87_CLIENT_FLOAT and BF2_NATIVE_X87; force-include Core/BuildConfig.h"
#endif
namespace bf2x87 {
// [CHOSEN, not recovered] Native ABI entry for the x64 compiler, which has no inline x87.
#if defined(_MSC_VER) && defined(_M_X64)
extern "C" void bf2_x87_perspective_scales(float fov, float aspect, float* x, float* y);
extern "C" float bf2_x87_cotangent(float angle);
#endif
#if defined(BF2X87_CLIENT_FLOAT)
// Real is binary32; the operations take binary64 operands (Operand), which hold every float,
// int32 and double load exactly (int64 up to 2^53), and round their result once to binary32. For binary32 operands
// that is the binary32 operation itself: binary64 has more than 2 * 24 + 2 bits, so rounding the
// binary64 sum, difference, product, quotient or root again gives the correctly rounded binary32
// result (and the compiler emits the binary32 instruction). Comparisons and integer conversions
// of an Operand are exact, as FCOM and FIST of a loaded value are.
using Real = float;
using Operand = double;
inline bool isNaN(Operand value) { return std::isnan(value); }
inline bool isFinite(Operand value) { return (std::isfinite)(value); }
inline Real abs(Real value) { return std::fabs(value); }
// FSQRT obeys precision control. FSIN, FCOS and FPATAN do not; binary64 libm rounded once to
// binary32 stands in for their extended results.
inline Real squareRoot(Operand value) { return static_cast<Real>(std::sqrt(value)); }
inline Real sinValue(Operand value) { return static_cast<Real>(std::sin(value)); }
inline Real cosValue(Operand value) { return static_cast<Real>(std::cos(value)); }
inline Real atanValue(Operand a, Operand b) { return static_cast<Real>(std::atan2(a, b)); }
#elif defined(BF2X87_SOFT_EXTENDED)
using Real = ExtendedFloat;
// Make ExtendedFloat's inline friend visible to qualified callers as well as ADL.
Real abs(Real value);
inline bool isNaN(Real value) { return value.isNaN(); }
inline bool isFinite(Real value) { return value.isFinite(); }
// Presentation-only transcendentals use binary64 libm on Apple silicon.
inline Real squareRoot(Real value)
{
    return value.squareRoot();
}
inline Real sinValue(Real value) { return Real(std::sin(static_cast<double>(value))); }
inline Real cosValue(Real value) { return Real(std::cos(static_cast<double>(value))); }
inline Real atanValue(Real a, Real b) { return Real(std::atan2(static_cast<double>(a), static_cast<double>(b))); }
#else
using Real = long double;
inline bool isNaN(Real value) { return std::isnan(value); }
inline bool isFinite(Real value) { return (std::isfinite)(value); } // (): tu_math.h defines an isfinite macro
inline Real abs(Real value) { return std::fabs(value); }
#if defined(_MSC_VER) && defined(_M_IX86) && defined(DEDICATED) && !DEDICATED
inline Real squareRoot(Real value)
{
    Real result;
    __asm {
        fld value
        fsqrt
        fstp result
    }
    return result;
}
#else
inline Real squareRoot(Real value)
{
#if DEDICATED && defined(BF2X87_NATIVE_EXTENDED) && (defined(__i386__) || defined(__x86_64__))
    // [CHOSEN, not recovered] Native x87 instruction carrier. ELF callers
    // (for example 08382819/0838285A) call libm only after unordered FSQRT.
    // A host sqrtl call here could set errno before SQRTF receives -0.
    Real result;
    __asm__ volatile("fsqrt" : "=t"(result) : "0"(value));
    return result;
#else
    return std::sqrt(value);
#endif
}
#endif
inline Real sinValue(Real value) { return std::sin(value); }
inline Real cosValue(Real value) { return std::cos(value); }
inline Real atanValue(Real a, Real b) { return std::atan2(a,b); }
#endif
#if !defined(BF2X87_CLIENT_FLOAT)
using Operand = Real;
#endif
#if DEDICATED && !defined(_MSC_VER) && !defined(BF2X87_SOFT_EXTENDED) && !defined(BF2X87_CLIENT_FLOAT)
// [CHOSEN, not recovered] An extended maths-library result in the native
// dedicated arm. It converts implicitly to Real only: a float or double local,
// assignment, member store, argument or return of the result does not compile;
// only store() and storeDouble() narrow it. The arithmetic helpers and operators
// below keep the type, so an expression built from the result cannot narrow
// silently either. (Real is long double here; ExtendedFloat, used where long
// double is not x87, already has only explicit narrowing.)
class LibraryReal
{
public:
    explicit LibraryReal(Real value) : m_value(value) {}
    operator Real() const { return m_value; }
    operator float() const = delete;
    operator double() const = delete;
private:
    Real m_value;
};
#define BF2_X87_LIBRARY_RESULT LibraryReal
#else
#define BF2_X87_LIBRARY_RESULT Real
#endif
#if DEDICATED && !defined(_MSC_VER)
// [CHOSEN, not recovered] The owner's fixed maths-library value policy.
// glibc i386 compositions are assumed, not an identification of the deployed libm.
// Instruction helpers above keep their separate client/Windows policies.
inline Real libraryValue(transcendental::Ext value)
{
#if defined(BF2X87_SOFT_EXTENDED)
    return Real::fromBinary80(value.sig,value.se);
#else
    unsigned char bytes[sizeof(Real)]={};
    std::memcpy(bytes,&value.sig,8);std::memcpy(bytes+8,&value.se,2);
    Real result;std::memcpy(&result,bytes,sizeof(result));return result;
#endif
}
inline transcendental::Ext libraryResult(transcendental::Op op,float a,float b=0)
{ return transcendental::evaluate(op,{transcendental::fromFloat(a),transcendental::fromFloat(b)}).value; }
inline transcendental::Ext libraryResult(transcendental::Op op,double a,double b=0)
{ return transcendental::evaluate(op,{transcendental::fromDouble(a),transcendental::fromDouble(b)}).value; }
#define BF2_X87_FLOAT_LIBRARY_HELPER(Name,Operation) \
inline BF2_X87_LIBRARY_RESULT lib##Name(float a) { return BF2_X87_LIBRARY_RESULT(libraryValue(libraryResult(transcendental::Op::Operation,a))); } \
inline float lib##Name##Stored(float a) { return transcendental::toFloat(libraryResult(transcendental::Op::Operation,a)); } \
inline double lib##Name##StoredDouble(float a) { return transcendental::toDouble(libraryResult(transcendental::Op::Operation,a)); }
BF2_X87_FLOAT_LIBRARY_HELPER(Sinf,ScalarSin)
BF2_X87_FLOAT_LIBRARY_HELPER(Cosf,ScalarCos)
BF2_X87_FLOAT_LIBRARY_HELPER(Tanf,ScalarTan)
BF2_X87_FLOAT_LIBRARY_HELPER(Asinf,Asinf)
BF2_X87_FLOAT_LIBRARY_HELPER(Acosf,Acosf)
BF2_X87_FLOAT_LIBRARY_HELPER(Atanf,Atanf)
BF2_X87_FLOAT_LIBRARY_HELPER(Expf,Expf)
BF2_X87_FLOAT_LIBRARY_HELPER(Logf,Logf)
BF2_X87_FLOAT_LIBRARY_HELPER(Log10f,Log10f)
#undef BF2_X87_FLOAT_LIBRARY_HELPER
inline BF2_X87_LIBRARY_RESULT libAtan2f(float y,float x)
{ return BF2_X87_LIBRARY_RESULT(libraryValue(libraryResult(transcendental::Op::Atan2f,x,y))); }
inline float libAtan2fStored(float y,float x)
{ return transcendental::toFloat(libraryResult(transcendental::Op::Atan2f,x,y)); }
inline double libAtan2fStoredDouble(float y,float x)
{ return transcendental::toDouble(libraryResult(transcendental::Op::Atan2f,x,y)); }
inline BF2_X87_LIBRARY_RESULT libPowf(float x,float y)
{ return BF2_X87_LIBRARY_RESULT(libraryValue(libraryResult(transcendental::Op::Powf,x,y))); }
inline float libPowfStored(float x,float y)
{ return transcendental::toFloat(libraryResult(transcendental::Op::Powf,x,y)); }
inline double libPowfStoredDouble(float x,float y)
{ return transcendental::toDouble(libraryResult(transcendental::Op::Powf,x,y)); }
#define BF2_X87_DOUBLE_LIBRARY_HELPER(Name,Operation) \
inline BF2_X87_LIBRARY_RESULT lib##Name(double a) { return BF2_X87_LIBRARY_RESULT(libraryValue(libraryResult(transcendental::Op::Operation,a))); } \
inline double lib##Name##Stored(double a) { return transcendental::toDouble(libraryResult(transcendental::Op::Operation,a)); } \
inline float lib##Name##StoredFloat(double a) { return transcendental::toFloat(libraryResult(transcendental::Op::Operation,a)); }
BF2_X87_DOUBLE_LIBRARY_HELPER(Sin,ScalarSin)
BF2_X87_DOUBLE_LIBRARY_HELPER(Cos,ScalarCos)
BF2_X87_DOUBLE_LIBRARY_HELPER(Acos,Acos)
BF2_X87_DOUBLE_LIBRARY_HELPER(Log,Log)
#undef BF2_X87_DOUBLE_LIBRARY_HELPER
#endif
// Load exactly, round after each arithmetic operation, and narrow only at stores.
template<class T> inline Real wide(T value)
{
    return Real(value);
}
// A load that must stay exact where Real is binary32: a double or a large integer that reaches a
// comparison, an integer conversion or a time difference without a binary32 rounding in between.
// The same as wide() elsewhere.
template<class T> inline Operand wideExact(T value)
{
    return Operand(value);
}
// A load whose value reaches a store, a select or a returned Real without an arithmetic operation.
// FLD of a signaling NaN raises invalid and loads it quiet. Where Real is binary32, an arithmetic
// operation does the same, and compare() and integer() raise invalid for every NaN; but a value
// that only passes through goes through no instruction at all: the optimizer folds float -> double -> float (GCC at -O2, Clang
// without -frounding-math) and storeDouble() is the identity, so the signaling NaN would be stored
// unchanged and invalid never raised. The binary32 arm performs the FLD step explicitly here; it
// is a range check and a branch that is not taken, on these loads only. Elsewhere the same as
// wideExact(): ExtendedFloat quiets the value itself, and the native arm leaves FLD to the compiler.
template<class T> inline Operand wideQuiet(T value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    // Keep FLD observable even when its only consumer is a store back to the
    // input width. Otherwise optimization can preserve a signaling NaN's bits.
    volatile Operand loaded = Operand(value);
    return loaded;
#else
    return Operand(value);
#endif
}
#if defined(BF2X87_CLIENT_FLOAT)
inline Real wideQuiet(float value)
{
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    // Signaling NaNs lie between the infinity and the first quiet NaN.
    if ((bits & 0x7fffffffU) - 0x7f800001U < 0x003fffffU) {
        std::feraiseexcept(FE_INVALID);
        bits |= 0x00400000U;
        std::memcpy(&value, &bits, sizeof(bits));
    }
    return value;
}
inline Operand wideQuiet(double value)
{
    std::uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    if ((bits & 0x7fffffffffffffffULL) - 0x7ff0000000000001ULL < 0x0007ffffffffffffULL) {
        std::feraiseexcept(FE_INVALID);
        bits |= 0x0008000000000000ULL;
        std::memcpy(&value, &bits, sizeof(bits));
    }
    return value;
}
#endif
// MSVC's legacy dedicated/AI, x86 and explicit extended opt-in arms remain exempt:
// long double is binary64 there. MSVC defines no __LDBL_MANT_DIG__, so these arms
// retain the existing long double selection rather than selecting software extended.
#if !defined(BF2X87_SOFT_EXTENDED) && !defined(BF2X87_CLIENT_FLOAT) && !defined(_MSC_VER)
static_assert(std::numeric_limits<long double>::digits == 64,
              "bf2x87: a non-x87 long double must select BF2X87_SOFT_EXTENDED");
#endif
#if defined(BF2X87_CLIENT_FLOAT)
inline Real add(Operand a, Operand b) { return static_cast<Real>(a + b); }
inline Real sub(Operand a, Operand b) { return static_cast<Real>(a - b); }
inline Real mul(Operand a, Operand b) { return static_cast<Real>(a * b); }
inline Real div(Operand a, Operand b) { return static_cast<Real>(a / b); }
inline float store(Operand value) { return static_cast<float>(value); }
inline double storeDouble(Operand value) { return value; }
#else
#if defined(BF2X87_SOFT_EXTENDED)
inline Real add(Real a, Real b) { return a + b; }
inline Real sub(Real a, Real b) { return a - b; }
inline Real mul(Real a, Real b) { return a * b; }
inline Real div(Real a, Real b) { return a / b; }
#else
#if defined(_MSC_VER) && defined(_M_IX86) && defined(DEDICATED) && !DEDICATED
// MSVC x86's Real is a binary64 carrier. Retain the original arithmetic instructions
// at the caller's precision control instead of allowing SSE2 binary64 operations.
inline Real add(Real a, Real b)
{
    Real r;
    __asm {
        fld a
        fadd b
        fstp r
    }
    return r;
}
inline Real sub(Real a, Real b)
{
    Real r;
    __asm {
        fld a
        fsub b
        fstp r
    }
    return r;
}
inline Real mul(Real a, Real b)
{
    Real r;
    __asm {
        fld a
        fmul b
        fstp r
    }
    return r;
}
inline Real div(Real a, Real b)
{
    Real r;
    __asm {
        fld a
        fdiv b
        fstp r
    }
    return r;
}
#else
inline Real add(Real a, Real b) { volatile Real r = a + b; return r; }
inline Real sub(Real a, Real b) { volatile Real r = a - b; return r; }
inline Real mul(Real a, Real b) { volatile Real r = a * b; return r; }
inline Real div(Real a, Real b) { volatile Real r = a / b; return r; }
#endif
#endif
inline float store(Real value) { volatile float r = static_cast<float>(value); return r; }
inline double storeDouble(Real value) { volatile double r = static_cast<double>(value); return r; }
#endif
#if DEDICATED && !defined(_MSC_VER) && !defined(BF2X87_SOFT_EXTENDED) && !defined(BF2X87_CLIENT_FLOAT)
// Arithmetic on a library result keeps the result type (see LibraryReal).
#define BF2_X87_LIBRARY_BINARY(Name, Op) \
inline LibraryReal Name(LibraryReal a, LibraryReal b) { return LibraryReal(Name(Real(a), Real(b))); } \
inline LibraryReal Name(LibraryReal a, Real b) { return LibraryReal(Name(Real(a), b)); } \
inline LibraryReal Name(Real a, LibraryReal b) { return LibraryReal(Name(a, Real(b))); } \
inline LibraryReal operator Op(LibraryReal a, LibraryReal b) { return Name(a, b); } \
inline LibraryReal operator Op(LibraryReal a, Real b) { return Name(a, b); } \
inline LibraryReal operator Op(Real a, LibraryReal b) { return Name(a, b); }
BF2_X87_LIBRARY_BINARY(add, +)
BF2_X87_LIBRARY_BINARY(sub, -)
BF2_X87_LIBRARY_BINARY(mul, *)
BF2_X87_LIBRARY_BINARY(div, /)
#undef BF2_X87_LIBRARY_BINARY
inline LibraryReal operator-(LibraryReal a) { return LibraryReal(-Real(a)); }
inline LibraryReal abs(LibraryReal a) { return LibraryReal(abs(Real(a))); }
#endif

#if DEDICATED && !defined(_MSC_VER)
// ELF 08382819..08382875 and 08166F0C..08166F4C: FSQRT leaves its
// argument live for the unordered arm, which replaces the root with libm's
// result after narrowing only the argument to the declared library width.
inline Real rootFloat(Real argument)
{
    const Real result=squareRoot(argument);
    return isNaN(result) ? wide(::sqrtf(store(argument))) : result;
}
inline Real rootDouble(Real argument)
{
    const Real result=squareRoot(argument);
    return isNaN(result) ? wide(::sqrt(storeDouble(argument))) : result;
}
#endif

// RendDX9 0x101C291B..0x101C2937: FPTAN keeps an extended transcendental result;
// FDIVR rounds the cotangent before the aspect multiply. Do not round the tangent first.
inline void perspectiveScales(float fov, float aspect, float& x, float& y)
{
#if defined(_MSC_VER) && defined(_M_X64) && defined(BF2X87_CLIENT_FLOAT)
    bf2_x87_perspective_scales(fov, aspect, &x, &y);
#elif defined(_MSC_VER) && defined(_M_IX86)
    const float half = 0.5f, one = 1.0f;
    float* px = &x;
    float* py = &y;
    __asm {
        fld fov
        fmul half
        fptan
        fstp st(0)
        fdivr one
        fld st(0)
        fmul aspect
        mov eax, px
        fstp dword ptr [eax]
        mov eax, py
        fstp dword ptr [eax]
    }
#elif defined(__i386__) || defined(__x86_64__)
    // [CHOSEN, not recovered] The native client has no D3D control-word setup on POSIX.
    // Apply its binary32 policy locally and restore the caller's precision and rounding mode.
    unsigned short saved, control;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    control = saved;
#if defined(BF2X87_CLIENT_FLOAT)
    control = static_cast<unsigned short>(control & ~0x0300u);
#endif
    const float half = 0.5f, one = 1.0f;
    __asm__ volatile(
        "fldcw %[control]\n\t"
        "flds %[fov]\n\tfmuls %[half]\n\tfptan\n\tfstp %%st(0)\n\t"
        "fdivrs %[one]\n\tfld %%st(0)\n\tfmuls %[aspect]\n\t"
        "fstps %[x]\n\tfstps %[y]\n\tfldcw %[saved]"
        : [x] "=m"(x), [y] "=m"(y)
        : [fov] "m"(fov), [half] "m"(half), [one] "m"(one), [aspect] "m"(aspect),
          [control] "m"(control), [saved] "m"(saved)
        : "st", "st(1)");
#else
    // [CHOSEN, not recovered] Non-x87 hosts approximate FPTAN with binary64 libm.
    // The transcendental stays binary64 until the first policy-rounded division.
    const double tangent = std::tan(static_cast<double>(mul(wide(fov), wide(0.5f))));
    const Real cotangent = div(wide(1.0f), wideExact(tangent));
    x = store(mul(cotangent, wide(aspect)));
    y = store(cotangent);
#endif
}

#if defined(BF2X87_CLIENT_FLOAT) || (defined(_MSC_VER) && defined(_M_IX86) && defined(DEDICATED) && !DEDICATED)
// RendDX9 0x101C2545..0x101C2563: the cosine and sine are divided before rounding.
inline float cotangentFromSinCos(float angle)
{
#if defined(_MSC_VER) && defined(_M_X64)
    return bf2_x87_cotangent(angle);
#elif defined(_MSC_VER) && defined(_M_IX86)
    float result;
    __asm {
        fld angle
        fcos
        fld angle
        fsin
        fdivp st(1), st(0)
        fstp result
    }
    return result;
#elif defined(__i386__) || defined(__x86_64__)
    // [CHOSEN, not recovered] Apply the client precision policy locally on POSIX.
    unsigned short saved, control;
    float result;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    control = static_cast<unsigned short>(saved & ~0x0300u);
    __asm__ volatile(
        "fldcw %[control]\n\tflds %[angle]\n\tfcos\n\t"
        "flds %[angle]\n\tfsin\n\tfdivrp %%st, %%st(1)\n\t"
        "fstps %[result]\n\tfldcw %[saved]"
        : [result] "=m"(result)
        : [angle] "m"(angle), [control] "m"(control), [saved] "m"(saved)
        : "st", "st(1)");
    return result;
#else
    // [CHOSEN, not recovered] Non-x87 hosts retain the libm results in binary64 until FDIV.
    return div(std::cos(static_cast<double>(angle)), std::sin(static_cast<double>(angle)));
#endif
}
#endif

// FCOM/FTST signal invalid for quiet NaNs too; the status is unordered.
inline bool unordered(Operand a, Operand b) { return isNaN(a) || isNaN(b); }
inline bool ordered(Operand a, Operand b) { return !unordered(a,b); }
inline void compare(Operand a, Operand b) { if (unordered(a,b)) std::feraiseexcept(FE_INVALID); }
// [PLATFORM] The dedicated ELF uses FUCOM*/UCOMISS throughout (for example
// Random::getNormal 0x08166ECE and collision culler 0x08372B52). PE images
// also use FCOM; retain their signaling comparisons in client/MSVC arms.
#if DEDICATED && !defined(_MSC_VER)
inline bool less(Operand a, Operand b) { return ordered(a,b) && a < b; }
inline bool lessEqual(Operand a, Operand b) { return ordered(a,b) && a <= b; }
inline bool greater(Operand a, Operand b) { return ordered(a,b) && a > b; }
inline bool greaterEqual(Operand a, Operand b) { return ordered(a,b) && a >= b; }
#else
inline bool less(Operand a, Operand b) { compare(a,b); return a < b; }
inline bool lessEqual(Operand a, Operand b) { compare(a,b); return a <= b; }
inline bool greater(Operand a, Operand b) { compare(a,b); return a > b; }
inline bool greaterEqual(Operand a, Operand b) { compare(a,b); return a >= b; }
#endif
// FUCOMI/FUCOMPI leave unordered flags without FCOM's invalid exception for a
// quiet NaN. Loading a signaling NaN remains the responsibility of wideQuiet.
inline bool quietLess(Operand a, Operand b) { return !isNaN(a) && !isNaN(b) && a < b; }
inline bool quietGreater(Operand a, Operand b) { return !isNaN(a) && !isNaN(b) && a > b; }
inline bool notLess(Operand a, Operand b) { return !less(a,b); }
inline bool greaterOrUnordered(Operand a, Operand b) { return !lessEqual(a,b); }

// FISTP integer indefinite on masked invalid. Check the rounded result before
// converting; a C++ out-of-range float-to-int cast has undefined behaviour.
// toIntRound follows the active rounding direction (nearest uses ties to even).
// Explicit truncation leaves the caller's rounding mode unchanged.
template<class T> inline T integer(Operand value, bool truncate = true)
{
    static_assert(std::numeric_limits<T>::is_signed && std::numeric_limits<T>::is_integer,
                  "signed FIST destination required");
#if defined(BF2X87_SOFT_EXTENDED)
    return value.integer<T>(truncate);
#else
#if defined(_MSC_VER) && defined(_M_X64)
    // The instruction does all of what follows: the integer indefinite and the invalid flag for what does not fit, the rounding
    // direction in use for toIntRound. The trees of a map ask for a few hundred thousand of these when the view jumps.
    if (sizeof(T) >= 4)
    {
        const __m128d number = _mm_set_sd(static_cast<double>(value));
        if (sizeof(T) == 8)
            return static_cast<T>(truncate ? _mm_cvttsd_si64(number) : _mm_cvtsd_si64(number));
        return static_cast<T>(truncate ? _mm_cvttsd_si32(number) : _mm_cvtsd_si32(number));
    }
#endif
    const Operand rounded = truncate ? std::trunc(value) : std::rint(value);
    const Operand bound = std::ldexp(1.0L, std::numeric_limits<T>::digits);
    if (!(rounded >= -bound && rounded < bound)) {
        std::feraiseexcept(FE_INVALID);
        return (std::numeric_limits<T>::min)(); // parenthesised: <windows.h> defines min
    }
    return static_cast<T>(rounded);
#endif
}
inline std::int32_t toIntTruncate(Operand value) { return integer<std::int32_t>(value); }
inline std::int32_t toIntRound(Operand value) { return integer<std::int32_t>(value, false); }
inline std::int64_t toInt64Truncate(Operand value) { return integer<std::int64_t>(value); }
inline std::int32_t lowWord(std::int64_t value)
{
    const std::uint32_t bits = static_cast<std::uint32_t>(value);
    std::int32_t result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}
// [CHOSEN, not recovered] An unsigned 32-bit cast of a floating value: the PE (_ftol2, a
// 64-bit FISTP) and x86-64 code (64-bit CVTTSD2SI) keep the low 32 bits, so a negative value
// wraps (-1.0 -> 0xFFFFFFFF). arm64 FCVTZU saturates it to 0 instead; use this where a
// negative or out-of-range value can reach the cast.
inline std::uint32_t lowUInt32(Operand value)
{
    return static_cast<std::uint32_t>(toInt64Truncate(value));
}
inline short lowShort(std::int64_t value)
{
    const std::uint16_t bits = static_cast<std::uint16_t>(value);
    short result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

} // namespace bf2x87
#endif

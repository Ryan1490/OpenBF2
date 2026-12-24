// [TEMP] Content-free checks of what one shader reads of the text of its effect (Platform/Gfx11/fx/EffectText.h): text in, text out, no
// compiler, card or game file.
#include "../BF2/Platform/Gfx11/fx/EffectText.h"
#include <cstdio>

namespace {
unsigned checks = 0, failures = 0;

void check(const std::string& text, const std::string& roots, const std::string& wanted, const char* message)
{
    ++checks;
    std::string got;
    if (!bf2gfx11::EffectText(text).shader(roots, got)) got = "whole";
    if (got == wanted) return;
    ++failures;
    std::printf("FAIL: %s\n  wanted %s\n  got    %s\n", message, wanted.c_str(), got.c_str());
}
} // namespace

int main()
{
    check("float4 A;\nfloat4 B;\nfloat4 a() : COLOR { return A; }\nfloat4 b() : COLOR { return B; }\n", "a",
          "float4 A;\nfloat4 a() : COLOR { return A; }\n", "a function and its constant, the others not");
    check("float4 A;\nfloat4 deep() { return A; }\nfloat4 mid() { return deep(); }\nfloat4 a() : COLOR { return mid(); }\n", "a",
          "float4 A;\nfloat4 deep() { return A; }\nfloat4 mid() { return deep(); }\nfloat4 a() : COLOR { return mid(); }\n", "what is called by what is called");
    check("float4 A;\nfloat4 B;\nfloat4 b(float4 c) { return c; }\nfloat4 x() { return A; }\n", "\nfloat4 bf2fx_entry() : COLOR\n{\n return b((B));\n}\n",
          "float4 B;\nfloat4 b(float4 c) { return c; }\n", "a constant that only the added entry point names");
    check("static const int N = 3;\nfloat4 Row[N];\nfloat4 Other[4];\nfloat4 a() : COLOR { return Row[1]; }\n", "a",
          "static const int N = 3;\nfloat4 Row[N];\nfloat4 a() : COLOR { return Row[1]; }\n", "a number that a declaration needs");
    check("float A, B;\nfloat C;\nfloat4 a() : COLOR { return B; }\n", "a", "float A, B;\nfloat4 a() : COLOR { return B; }\n", "a statement with two constants stays whole");
    check("float4 Fixed : register(c4);\nfloat4 B;\nfloat4 a() : COLOR { return 1; }\n", "a", "float4 Fixed : register(c4);\nfloat4 a() : COLOR { return 1; }\n",
          "a constant with a register of its own stays");
    check("struct S { float4 p : POSITION; };\nfloat4 B;\nfloat4 a(S i) : COLOR { return i.p; }\n", "a", "struct S { float4 p : POSITION; };\nfloat4 a(S i) : COLOR { return i.p; }\n",
          "structs stay");
    check("float f(float x) { return x; }\nfloat f(float2 x) { return x.x; }\nfloat4 a() : COLOR { return f(1.0); }\n", "a",
          "float f(float x) { return x; }\nfloat f(float2 x) { return x.x; }\nfloat4 a() : COLOR { return f(1.0); }\n", "all functions of a name");
    check("#line 1 \"x.fx\"\nfloat4   A;\n#line 7 \"y.fx\"\n\nfloat4 a() : COLOR\n{\n#line 9\n    return A;\n}\n", "a", "float4 A;\nfloat4 a() : COLOR { return A; }\n",
          "no #line, one blank");
    check("#pragma pack_matrix(row_major)\nfloat4x4 A;\nfloat4 a() : COLOR { return A[0]; }\n", "a", "whole", "another directive: the text stays whole");
    std::string one, two;
    bf2gfx11::EffectText("float U;\nfloat4 A;\nfloat4 u() { return U; }\nfloat4 a() : COLOR { return A; }\n").shader("a", one);
    bf2gfx11::EffectText("float4 A;\n\nfloat V;\nfloat4 v() { return V * 2; }\nfloat4 a() : COLOR\n{ return A; }\n").shader("a", two);
    ++checks;
    if (one != two || one.empty()) {
        ++failures;
        std::printf("FAIL: two variants with the same shader\n  %s\n  %s\n", one.c_str(), two.c_str());
    }
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures != 0;
}

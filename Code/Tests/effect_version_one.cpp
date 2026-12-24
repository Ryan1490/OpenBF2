// [TEMP] Content-free checks of the constants of pixel shaders 1.1 to 1.4 (Platform/Gfx11/fx/VersionOne.h): text in, text out, no
// compiler, card or game file.
#include "../BF2/Platform/Gfx11/fx/VersionOne.h"
#include <cstdio>

namespace {
unsigned checks = 0, failures = 0;

// The functions `body` behind these constants, limited; without what stands before it.
std::string limited(const std::string& body)
{
    static const std::string head =
        "float4 Fog : FogColor;\nfloat Night;\nfloat4x4 Turn;\nhalf3 Soft = { 1, 2, 3 };\nfloat4 Row[3];\nint Count;\n"
        "static const float4 Fixed = { 2, 2, 2, 2 };\nstruct VS { float4 Fog : COLOR0; float2 at : TEXCOORD0; };\n";
    bf2fx::src::Effect effect;
    bf2fx::src::Error error;
    if (!bf2fx::src::parse(head + body, effect, error)) return "parse: " + error.message;
    const std::string out = bf2gfx11::limitConstants(head + body, effect);
    return out.compare(0, head.size(), head) ? "the head changed: " + out : out.substr(head.size());
}

void check(const std::string& body, const std::string& wanted, const char* message)
{
    ++checks;
    const std::string got = limited(body);
    if (got == wanted) return;
    ++failures;
    std::printf("FAIL: %s\n  wanted %s\n  got    %s\n", message, wanted.c_str(), got.c_str());
}
} // namespace

int main()
{
    check("float4 a(VS i) : COLOR { return i.Fog * Fog; }", "float4 a(VS i) : COLOR { return i.Fog * clamp(Fog, -1, 1); }",
          "a constant is limited, a member of its name is not");
    check("float3 a() { return Fog.rgb * Night + Soft; }",
          "float3 a() { return clamp(Fog, -1, 1).rgb * clamp(Night, -1, 1) + clamp(Soft, -1, 1); }", "parts, numbers and half3");
    check("float4 a() { return Fog; }", "float4 a() { return clamp(Fog, -1, 1); }", "return is not a type");
    check("float4 a(float4 v) { return mul(v, Turn); }", "float4 a(float4 v) { return mul(v, clamp(Turn, -1, 1)); }", "a matrix");
    check("float4 a(float4 Fog) { return Fog * Night; }", "float4 a(float4 Fog) { return Fog * clamp(Night, -1, 1); }",
          "a parameter hides the constant");
    check("float4 a() { float4 Fog = 1; return Fog; }", "float4 a() { float4 Fog = 1; return Fog; }", "a variable hides the constant");
    check("float4 a() { return Row[1] * Count * Fixed; }", "float4 a() { return Row[1] * Count * Fixed; }",
          "arrays, whole numbers and const stay");
    check("float4 a() { /* Fog */ return 1; // Fog\n }", "float4 a() { /* Fog */ return 1; // Fog\n }", "comments stay");
    check("float4 b(float4 c, uniform float4 Fog) { return c * Fog; }\nfloat4 a(float4 c : COLOR0) : COLOR { return b(c, Fog); }",
          "float4 b(float4 c, uniform float4 Fog) { return c * Fog; }\nfloat4 a(float4 c : COLOR0) : COLOR { return b(c, clamp(Fog, -1, 1)); }",
          "a constant is limited where it is handed over");
    check("float4 a(float x) { if (x > Night) { return Fog; } else return 0; }",
          "float4 a(float x) { if (x > clamp(Night, -1, 1)) { return clamp(Fog, -1, 1); } else return 0; }", "inner blocks and comparisons");
    check("float a() { Night += 236; return Night; }\nfloat b() { return Night; }",
          "float a() { Night += 236; return Night; }\nfloat b() { return clamp(Night, -1, 1); }", "a function that changes a constant keeps it");
    check("float4 a() { Fog.rgb = 0; return Fog; }", "float4 a() { Fog.rgb = 0; return Fog; }", "a part that is changed");
    check("bool a() { return Night == 1 || Night + 2 >= 3 || Night - -1 > 0; }",
          "bool a() { return clamp(Night, -1, 1) == 1 || clamp(Night, -1, 1) + 2 >= 3 || clamp(Night, -1, 1) - -1 > 0; }",
          "comparisons and sums change nothing");
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures != 0;
}

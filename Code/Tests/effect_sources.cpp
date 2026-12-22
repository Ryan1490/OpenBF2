// [TEMP] Content-free checks of the effect cache key (RendDX9/Ra/EffectSources.h): synthetic source
// files in a map, no renderer, archive or compiler.
#include "../BF2/RendDX9/Ra/EffectSources.h"
#include <cstdio>

using namespace dice::hfe::dx9rend::Ra;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}

std::map<std::string, std::string> files;
int reads = 0;
bool readFile(const std::string& name, std::string& text)
{
    ++reads;
    const std::map<std::string, std::string>::const_iterator found = files.find(name);
    if (found == files.end())
        return false;
    text = found->second;
    return true;
}

SourceHash hashOf(EffectSources& sources, const char* first, const char* second = 0)
{
    std::vector<std::string> roots(1, first);
    if (second)
        roots.push_back(second);
    return sources.hash(roots);
}

// The key of `root` after `name` is set to `text`, or removed when `text` is null.
SourceHash hashAfter(const char* root, const char* name, const char* text)
{
    const std::map<std::string, std::string> saved = files;
    if (text)
        files[name] = text;
    else
        files.erase(name);
    EffectSources sources(&readFile);
    const SourceHash result = hashOf(sources, root);
    files = saved;
    return result;
}
}

int main()
{
    {
        const std::vector<std::string> names = includedFiles(
            "#include \"shaders/A.fx\"\r\n\t# include\t<shaders/B.fx>\n//#include \"no1\"\nfloat x; #include \"no2\"\n"
            "#includes \"no3\"\n#include no4\n#include \"no5\n#include \"shaders/C.fx\"");
        check(names.size() == 3, "three includes are found");
        check(names.size() == 3 && names[0] == "shaders/a.fx" && names[1] == "shaders/b.fx"
              && names[2] == "shaders/c.fx", "in order, lower case, quoted or bracketed, up to the last line");
        check(includedFiles("").empty(), "an empty file includes nothing");
    }

    files["shaders/one.fx"]     = "#include \"Shaders/Common.fx\"\nfloat a;";
    files["shaders/two.fx"]     = "#include \"shaders/other.fx\"\nfloat a;";
    files["shaders/common.fx"]  = "#include \"shaders/types.fx\"\n#include \"shaders/one.fx\"\n";
    files["shaders/types.fx"]   = "half4 t;";
    files["shaders/other.fx"]   = "";

    EffectSources sources(&readFile);
    const SourceHash one = hashOf(sources, "shaders/one.fx");
    check(reads == 3, "each file is read once, and files that include each other end");
    check(hashOf(sources, "shaders/one.fx") == one && reads == 3, "the same key again, without reading");
    check(hashOf(sources, "Shaders/One.fx") == one, "the case of a name does not matter");
    check(hashOf(sources, "shaders/two.fx") != one, "another effect has another key");
    check(hashOf(sources, "shaders/one.fx", "shaders/two.fx") != one, "a second root counts");

    check(hashAfter("shaders/one.fx", "shaders/types.fx", "half4 u;") != one, "a file two includes away counts");
    check(hashAfter("shaders/one.fx", "shaders/other.fx", "changed") == one, "a file that is not included does not");
    check(hashAfter("shaders/one.fx", "shaders/types.fx", 0) != one, "a file that is gone counts");
    check(hashAfter("shaders/one.fx", "shaders/types.fx", "") != hashAfter("shaders/one.fx", "shaders/types.fx", 0),
          "an empty file is not a missing one");

    files["shaders/types.fx"] = "half4 u;";
    check(hashOf(sources, "shaders/one.fx") == one, "a change is not seen until the sources are cleared");
    sources.clear();
    check(hashOf(sources, "shaders/one.fx") != one, "and is seen afterwards");
    check(sources.exists("shaders/one.fx") && !sources.exists("shaders/none.fx"), "exists");

    {
        reads = 0;
        EffectFiles read;
        read["shaders/types.fx"] = "read before";
        std::vector<std::string> roots(1, "Shaders/One.fx");
        roots.push_back("shaders/none.fx");
        sources.read(roots, read);
        check(read.size() == 3 && read["shaders/one.fx"] == files["shaders/one.fx"]
              && read["shaders/common.fx"] == files["shaders/common.fx"],
              "the text of a file and of all it includes, without the missing one");
        check(read["shaders/types.fx"] == "read before" && reads == 3, "what was read is not read again");
    }

    check(sourceHash("a", 1) == 0xAF63DC4C8601EC8Cull, "the published FNV-1a value for \"a\"");

    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}

// [CHOSEN, not recovered] docs/lamps.md. The text of a program for the graphics card, from the shaders of the engine: a line #include "name" brings in the file of that name, for the compiler
// is given nothing but text.
#ifndef GEOM_LAMPS_CARDTEXT_H
#define GEOM_LAMPS_CARDTEXT_H

#include "../../../RendDX9Abi/EngineFile.h"

#include <string>

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {

// Empty when one of them is missing.
inline std::string cardText(const std::string& name, int deep = 0)
{
    ::renddx9abi::EngineFileData file = ::renddx9abi::readEngineFile(("shaders/" + name).c_str());
    std::string text;
    if (file.ok())
        text.assign(reinterpret_cast<const char*>(file.data), file.size);
    ::renddx9abi::freeEngineFile(file);
    static const std::string kBrings = "#include \"";
    for (std::string::size_type at = text.find(kBrings); at != std::string::npos && deep < 4; at = text.find(kBrings, at))
    {
        const std::string::size_type from = at + kBrings.size(), to = text.find('"', from);
        const std::string brought = to == std::string::npos ? std::string() : cardText(text.substr(from, to - from), deep + 1);
        if (brought.empty())
            return std::string();
        text.replace(at, to + 1 - at, brought + "\n");
        at += brought.size();
    }
    return text;
}

} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_LAMPS_CARDTEXT_H

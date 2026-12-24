// contents() for a test: contents.con as it comes with the pages, without a mod. The one of the game is in Menu/Modern/ModernMenuContents.cpp.
#ifndef TESTS_SHIPPED_CONTENTS_H
#define TESTS_SHIPPED_CONTENTS_H

#include "../BF2/Game/Pages/PageContents.h"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

const Contents& contents()
{
    static Contents s_contents;
    static bool s_read = false;
    if (s_read)
        return s_contents;
    s_read = true;
    const std::string here = __FILE__;
    const std::string::size_type slash = here.find_last_of("\\/");
    std::ifstream file((slash == std::string::npos ? std::string(".") : here.substr(0, slash)) + "/../BF2/Menu/Modern/pages/contents.con", std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    std::vector<std::string> complaints;
    s_contents.take(text.str(), std::vector<Line>(), complaints);
    return s_contents;
}

} // namespace pages
} // namespace hfe
} // namespace dice

#endif // TESTS_SHIPPED_CONTENTS_H

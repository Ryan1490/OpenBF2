// [CHOSEN, not recovered] A look into an archive that is not mounted: the names in it, or one of its files. The menu asks
// about levels that are not loaded.

#ifndef IO_FILE_ZIPPEEK_H
#define IO_FILE_ZIPPEEK_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace io {
namespace zippeek {

// Both take the path of the archive as the operating system knows it. Empty when there is no such archive or file; the
// names of files are compared without regard to case.
std::vector<std::string> names(const std::string& archive);
struct Entry
{
    std::string  name;
    unsigned int check, size;               // CRC-32 and bytes of the file itself
};
std::vector<Entry> entries(const std::string& archive);
std::string read(const std::string& archive, const std::string& name);

} // namespace zippeek
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_FILE_ZIPPEEK_H

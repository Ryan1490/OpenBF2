// [CHOSEN, not recovered] The key that says whether a compiled effect on disk still matches the
// shader files it came from. docs/retail-fixes.md, "Compiled effects follow the shaders and the
// video settings in use".

#ifndef RENDDX9_RA_EFFECTSOURCES_H
#define RENDDX9_RA_EFFECTSOURCES_H

#include <cctype>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

typedef unsigned long long SourceHash;

// The text of shader files, by lower-case name.
typedef std::map<std::string, std::string> EffectFiles;

// FNV-1a, 64 bits. `hash` continues an earlier result.
inline SourceHash sourceHash(const void* data, std::size_t size, SourceHash hash = 0xCBF29CE484222325ull)
{
    const unsigned char* const bytes = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * 0x100000001B3ull;
    return hash;
}

inline std::string loweredName(std::string name)
{
    for (std::size_t i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    return name;
}

// Lists the files that a source includes, in order and in lower case. Includes inside an inactive
// #if or a block comment are listed too.
inline std::vector<std::string> includedFiles(const std::string& text)
{
    std::vector<std::string> names;
    for (std::size_t at = 0; at < text.size(); )
    {
        std::size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line(text, at, end - at);
        at = end + 1;

        std::size_t i = line.find_first_not_of(" \t");
        if (i == std::string::npos || line[i] != '#')
            continue;
        i = line.find_first_not_of(" \t", i + 1);
        if (i == std::string::npos || line.compare(i, 7, "include") != 0)
            continue;
        i = line.find_first_not_of(" \t", i + 7);
        if (i == std::string::npos || (line[i] != '"' && line[i] != '<'))
            continue;
        const std::size_t close = line.find(line[i] == '"' ? '"' : '>', i + 1);
        if (close != std::string::npos)
            names.push_back(loweredName(line.substr(i + 1, close - i - 1)));
    }
    return names;
}

// Hashes shader files together with everything they include. Files are read once, until clear().
class EffectSources
{
public:
    // Reads a file by the name an include gives. Returns false when there is none.
    typedef bool (*Reader)(const std::string& name, std::string& text);

    explicit EffectSources(Reader reader) : m_reader(reader) {}

    // Forgets the files, so that the next hash sees changed ones.
    void clear() { m_files.clear(); }

    bool exists(const std::string& name) { return file(loweredName(name)).present; }

    // Whether the text of a file begins with this. False for a missing file.
    bool begins(const std::string& name, const std::string& with) { return file(loweredName(name)).start.compare(0, with.size(), with) == 0; }

    // Returns one key for `roots` and all that they include. A missing file counts as missing.
    SourceHash hash(const std::vector<std::string>& roots)
    {
        SourceHash result = sourceHash(0, 0);
        std::set<std::string> seen;
        std::vector<std::string> pending(roots.rbegin(), roots.rend());
        while (!pending.empty())
        {
            const std::string name = loweredName(pending.back());
            pending.pop_back();
            if (!seen.insert(name).second)
                continue;
            const File& f = file(name);
            result = sourceHash(&f.contents, sizeof(f.contents), result);
            pending.insert(pending.end(), f.includes.rbegin(), f.includes.rend());
        }
        return result;
    }

    // Adds the text of `roots`, and of all that they include, to `files`. What is there already is not
    // read again, and a missing file is left out.
    void read(const std::vector<std::string>& roots, EffectFiles& files) const
    {
        std::vector<std::string> pending(roots);
        while (!pending.empty())
        {
            const std::string name = loweredName(pending.back());
            pending.pop_back();
            std::string text;
            if (files.count(name) || !m_reader(name, text))
                continue;
            const std::vector<std::string> includes = includedFiles(text);
            pending.insert(pending.end(), includes.begin(), includes.end());
            files[name].swap(text);
        }
    }

private:
    struct File
    {
        bool                     present;
        SourceHash               contents;   // 0 for a missing file
        std::string              start;      // its first characters
        std::vector<std::string> includes;
    };

    const File& file(const std::string& name)
    {
        const std::map<std::string, File>::const_iterator known = m_files.find(name);
        if (known != m_files.end())
            return known->second;
        File read = File();
        std::string text;
        if (m_reader(name, text))
        {
            read.present  = true;
            read.contents = sourceHash(text.data(), text.size());
            read.start    = text.substr(0, 40);
            read.includes = includedFiles(text);
        }
        return m_files.insert(std::make_pair(name, read)).first->second;
    }

    Reader                      m_reader;
    std::map<std::string, File> m_files;
};

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_RA_EFFECTSOURCES_H

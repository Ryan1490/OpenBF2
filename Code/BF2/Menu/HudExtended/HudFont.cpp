// [CHOSEN, not recovered] See HudFont.h. FreeType is there for the pages already.
#include "HudFont.h"
#if !DEDICATED && defined(BF2_HUD_FREETYPE)
#include "HudExtended.h"

#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../External/BFMeme/Quad.h"
#include "../../Game/Functions/ModLog.h"
#include "../../GeomMisc/MenuRend/IMemeTexture.h"
#include "../../IO/File/FileManager.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace dice {
namespace hfe {
extern ClassManager* classManager;
namespace hud {
namespace extended {

namespace {

const int kEdge = 1;                            // dots of nothing around a letter, so that it fades there when it is turned or sized

// What a byte of the texts of the game above 127 is.
int codeOf(int character)
{
    static const unsigned short high[32] = { 0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
        0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178 };
    const int code = character < 0 ? character & 0xFF : character;
    return code >= 0x80 && code < 0xA0 ? high[code - 0x80] : code;
}

bool readFile(const std::string& name, std::vector<unsigned char>& out)
{
    // The mod's own, as the game finds all its files; else the one that OpenBF2 brings for its pages.
    io::IStream* const file = io::fileManager->fileExists(name) ? io::fileManager->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : nullptr;
    if (file)
    {
        const int size = file->getAvailableBytes();
        if (size > 0 && size < 64 * 1024 * 1024)
        {
            out.resize(static_cast<size_t>(size));
            if (file->read(out.data(), static_cast<unsigned int>(size)) != static_cast<unsigned int>(size))
                out.clear();
        }
        file->release();
        return !out.empty();
    }
#if defined(_WIN32)
    char        program[MAX_PATH] = "";
    GetModuleFileNameA(0, program, MAX_PATH);
    std::string path = program;
    path = path.substr(0, path.find_last_of("\\/") + 1) + "ModernMenu/" + name;
#else
    const std::string path = "ModernMenu/" + name;
#endif
    if (std::FILE* const own = std::fopen(path.c_str(), "rb"))
    {
        unsigned char some[4096];
        for (size_t read = std::fread(some, 1, sizeof(some), own); read; read = std::fread(some, 1, sizeof(some), own))
            out.insert(out.end(), some, some + read);
        std::fclose(own);
    }
    return !out.empty();
}

bool divided(const std::string& name, std::string& file, double& size)
{
    const size_t mark = name.find_last_of(':');
    if (mark == std::string::npos || mark < 5)
        return false;
    file = name.substr(0, mark);
    std::string end = file.substr(file.size() - 4);
    for (char& one : end)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    size = std::atof(name.c_str() + mark + 1);
    return (end == ".ttf" || end == ".otf" || end == ".ttc") && size > 0.0;
}

class OutlineFont final : public menu::Font
{
public:
    OutlineFont(const std::string& name, double size) : menu::Font(name.c_str()), m_size(size) {}
    ~OutlineFont() override
    {
        if (m_face)
            FT_Done_Face(m_face);
        if (m_picture)
            m_picture->release();
    }
    bool open(const std::string& file)
    {
        static FT_Library s_library = nullptr;
        if (!s_library && FT_Init_FreeType(&s_library))
            return false;
        return readFile(file, m_file) && !FT_New_Memory_Face(s_library, m_file.data(), static_cast<FT_Long>(m_file.size()), 0, &m_face) && FT_IS_SCALABLE(m_face);
    }

    float getHeight() override
    {
        prepare();
        return static_cast<float>((m_face->size->metrics.ascender - m_face->size->metrics.descender) / 64.0 * m_high);
    }
    bool getGlyphMetrics(int character, meme::GlyphMetrics* out) override
    {
        prepare();
        const Letter& letter = letterOf(codeOf(character));
        out->leftBearing = static_cast<float>(letter.left * m_wide);
        out->width = static_cast<float>(letter.width * m_wide);
        out->rightBearing = static_cast<float>((letter.advance - letter.left - letter.width) * m_wide);
        out->height = static_cast<float>(letter.height * m_high);
        out->verticalOffset = static_cast<float>(letter.top * m_high);
        return true;
    }
    bool drawCharacter(int character, meme::Quad* quad) override
    {
        prepare();
        const Letter& letter = letterOf(codeOf(character));
        if (!letter.width || !m_picture)
            return true;
        meme::QuadCorner* const at = quad->corners;
        const float wide = at[1].x - at[0].x, high = at[3].y - at[0].y;
        // Neither turned nor sized: each of its dots on one of the screen.
        if (at[0].y == at[1].y && at[0].x == at[3].x && std::fabs(wide - letter.width * m_wide) < 0.01 * wide && std::fabs(high - letter.height * m_high) < 0.01 * high)
        {
            float x = at[0].x, y = at[0].y;
            ontoDot(x, y);
            at[0].x = at[3].x = x;
            at[1].x = at[2].x = x + static_cast<float>(letter.width * m_wide);
            at[0].y = at[1].y = y;
            at[2].y = at[3].y = y + static_cast<float>(letter.height * m_high);
        }
        const float u = 1.0f / m_side, v = 1.0f / m_side;
        m_picture->drawUV(quad, letter.x * u, letter.y * v, (letter.x + letter.width) * u, (letter.y + letter.height) * v);
        return true;
    }

private:
    struct Letter { int x = 0, y = 0, width = 0, height = 0, left = 0, top = 0; double advance = 0.0; };

    // For the size of the screen in use; anew when that changes.
    void prepare()
    {
        const double high = pixelSize(), wide = high / unitShape(nullptr);
        if (high == m_high && wide == m_wide)
            return;
        m_high = high;
        m_wide = wide;
        FT_Set_Char_Size(m_face, static_cast<FT_F26Dot6>(m_size / wide * 64.0 + 0.5), static_cast<FT_F26Dot6>(m_size / high * 64.0 + 0.5), 72, 72);
        m_side = 256;
        while (m_side < 2048 && m_side * static_cast<double>(m_side) < 110.0 * (m_size / wide * 0.7 + 2.0) * (m_size / high * 1.1 + 2.0))
            m_side *= 2;
        begin();
        for (int code = 32; code < 127; ++code)
            letterOf(code);
    }
    void begin()
    {
        m_letters.clear();
        m_dots.assign(static_cast<size_t>(m_side) * m_side * 4, 0);
        for (size_t i = 0; i < m_dots.size(); i += 4)
            m_dots[i] = m_dots[i + 1] = m_dots[i + 2] = 255;                // white all over: only how much is seen differs
        m_x = m_y = m_row = 0;
        m_changed = true;
    }
    const Letter& letterOf(int code)
    {
        const std::map<int, Letter>::const_iterator there = m_letters.find(code);
        if (there != m_letters.end())
        {
            show();
            return there->second;
        }
        Letter letter;
        if (!FT_Load_Char(m_face, static_cast<FT_ULong>(code), FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT))
        {
            const FT_GlyphSlot slot = m_face->glyph;
            const int          width = static_cast<int>(slot->bitmap.width), height = static_cast<int>(slot->bitmap.rows);
            letter.advance = slot->linearHoriAdvance / 65536.0;
            if (width && height && width + 2 * kEdge <= m_side && height + 2 * kEdge <= m_side)
            {
                if (m_x + width + 2 * kEdge > m_side)
                {
                    m_x = 0;
                    m_y += m_row;
                    m_row = 0;
                }
                if (m_y + height + 2 * kEdge > m_side)
                    begin();                                                 // full: what is needed comes back by itself
                letter.x = m_x;
                letter.y = m_y;
                letter.width = width + 2 * kEdge;
                letter.height = height + 2 * kEdge;
                letter.left = slot->bitmap_left - kEdge;
                letter.top = static_cast<int>(m_face->size->metrics.ascender / 64) - slot->bitmap_top - kEdge;
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x)
                        m_dots[(static_cast<size_t>(m_y + kEdge + y) * m_side + m_x + kEdge + x) * 4 + 3] = slot->bitmap.buffer[y * slot->bitmap.pitch + x];
                m_x += letter.width;
                m_row = (std::max)(m_row, letter.height);
                m_changed = true;
            }
        }
        return m_letters.emplace(code, letter).first->second;
    }
    void show()                                                              // before the first letter that is drawn after a change
    {
        if (!m_changed)
            return;
        m_changed = false;
        if (!m_picture)
            m_picture = static_cast<geom::IMemeTexture*>(classManager->createInstance(geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr));
        if (m_picture)
            if (const geom::MemePixels* const pixels = static_cast<const geom::MemePixels*>(m_picture->queryInterface(geom::kPixelsQuery)))
                pixels->set(m_picture, m_side, m_side, m_dots.data());
    }

    double                     m_size, m_high = 0.0, m_wide = 0.0;           // units; and units of one dot
    std::vector<unsigned char> m_file, m_dots;
    FT_Face                    m_face = nullptr;
    geom::IMemeTexture*        m_picture = nullptr;
    std::map<int, Letter>      m_letters;
    int                        m_side = 256, m_x = 0, m_y = 0, m_row = 0;
    bool                       m_changed = false;
};

} // anonymous namespace

bool isOutlineFont(const std::string& name)
{
    std::string file;
    double      size;
    return divided(name, file, size);
}

menu::Font* loadOutlineFont(const std::string& name)
{
    std::string file;
    double      size;
    if (!divided(name, file, size))
        return nullptr;
    OutlineFont* const font = new OutlineFont(name, size);
    if (font->open(file))
        return font;
    delete font;
    return nullptr;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#elif !DEDICATED

// A build without the pages has no FreeType: there the fonts of 2005 are all there is.
namespace dice {
namespace hfe {
namespace hud {
namespace extended {
bool        isOutlineFont(const std::string&) { return false; }
menu::Font* loadOutlineFont(const std::string&) { return nullptr; }
} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif

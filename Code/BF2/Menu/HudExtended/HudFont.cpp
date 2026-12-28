// [CHOSEN, not recovered] See HudFont.h. FreeType is there for the pages already.
#include "HudFont.h"
#if !DEDICATED && defined(BF2_HUD_FREETYPE)
#include "HudExtended.h"
#include "HudQuad.h"
#include "HudSheet.h"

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
#include <memory>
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

// The letters of all these fonts lie in a few pictures that they share: what is drawn one after another out of one picture goes to the card at once, and what goes
// there costs far more than a letter. Another size of the screen: all of them anew.
struct Page
{
    std::unique_ptr<Sheet> sheet;
    geom::IMemeTexture*    picture = nullptr;                   // for as long as the program runs
};
struct Pages
{
    std::vector<Page> all;
    size_t            now = 0;                                  // of the letter before
    unsigned          made = 1;                                 // counts up when the letters have to be drawn again
    double            high = 0.0, wide = 0.0;                   // units of one dot
} s_pages;
const size_t kPages = 8;

// Before the first quad that is drawn out of it after a change.
geom::IMemeTexture* pictureOf(Page& page)
{
    int x, y, wide, high;
    if (!page.sheet->news(x, y, wide, high))
        return page.picture;
    const int side = page.sheet->side();
    if (!page.picture)
    {
        page.picture = static_cast<geom::IMemeTexture*>(classManager->createInstance(geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr));
        x = y = 0;
        wide = high = side;
    }
    if (const geom::MemePixels* const pixels = page.picture ? static_cast<const geom::MemePixels*>(page.picture->queryInterface(geom::kPixelsQuery)) : nullptr)
    {
        if (wide == side && high == side)
            pixels->set(page.picture, side, side, page.sheet->dots());
        else
            pixels->part(page.picture, x, y, wide, high, page.sheet->dots() + (static_cast<size_t>(y) * side + x) * 4, side * 4);
    }
    return page.picture;
}

// One for letters that need that much of it, in dots. A letter that is larger than others gets a larger one.
size_t pageFor(double dots, int atLeast)
{
    int side = 600.0 / s_pages.high > 1250.0 ? 2048 : 1024;
    while (side < 4096 && (side < atLeast + 8 || side * static_cast<double>(side) < dots))
        side *= 2;
    if (s_pages.all.size() >= kPages)                           // more than anybody shows at once: what is needed comes back by itself
    {
        for (Page& one : s_pages.all)
            one.sheet.reset(new Sheet(one.sheet->side()));
        ++s_pages.made;
        for (size_t i = 0; i < s_pages.all.size(); ++i)
            if (s_pages.all[i].sheet->side() >= side)
                return i;
        s_pages.all.back().sheet.reset(new Sheet(side));
        return s_pages.all.size() - 1;
    }
    s_pages.all.emplace_back();
    s_pages.all.back().sheet.reset(new Sheet(side));
    return s_pages.all.size() - 1;
}

class OutlineFont final : public menu::Font
{
public:
    OutlineFont(const std::string& name, double size) : menu::Font(name.c_str()), m_size(size) {}
    ~OutlineFont() override
    {
        if (m_face)
            FT_Done_Face(m_face);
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
        return static_cast<float>((m_face->size->metrics.ascender - m_face->size->metrics.descender) / 64.0 * s_pages.high);
    }
    bool getGlyphMetrics(int character, meme::GlyphMetrics* out) override
    {
        prepare();
        const Letter& letter = letterOf(codeOf(character));
        const double  wide = s_pages.wide, high = s_pages.high;
        out->leftBearing = static_cast<float>(letter.left * wide);
        out->width = static_cast<float>(letter.width * wide);
        out->rightBearing = static_cast<float>((letter.advance - letter.left - letter.width) * wide);
        out->height = static_cast<float>(letter.height * high);
        out->verticalOffset = static_cast<float>(letter.top * high);
        return true;
    }
    bool drawCharacter(int character, meme::Quad* quad) override
    {
        prepare();
        const Letter& letter = letterOf(codeOf(character));
        if (!letter.width)
            return true;
        s_pages.now = m_page;
        geom::IMemeTexture* const picture = pictureOf(s_pages.all[m_page]);
        if (!picture)
            return true;
        meme::QuadCorner* const at = quad->corners;
        const float wide = at[1].x - at[0].x, high = at[3].y - at[0].y, ownWide = static_cast<float>(letter.width * s_pages.wide), ownHigh = static_cast<float>(letter.height * s_pages.high);
        // Neither turned nor sized: each of its dots on one of the screen.
        if (at[0].y == at[1].y && at[0].x == at[3].x && std::fabs(wide - ownWide) < 0.01f * wide && std::fabs(high - ownHigh) < 0.01f * high)
        {
            float x = at[0].x, y = at[0].y;
            ontoDot(x, y);
            at[0].x = at[3].x = x;
            at[1].x = at[2].x = x + ownWide;
            at[0].y = at[1].y = y;
            at[2].y = at[3].y = y + ownHigh;
        }
        const Uncut whole(*quad);
        const float one = 1.0f / s_pages.all[m_page].sheet->side();
        picture->drawUV(quad, letter.x * one, letter.y * one, (letter.x + letter.width) * one, (letter.y + letter.height) * one);
        return true;
    }

private:
    struct Letter { int x = 0, y = 0, width = 0, height = 0, left = 0, top = 0; double advance = 0.0; bool there = false; };

    // For the size of the screen in use; anew when that changes.
    void prepare()
    {
        const double high = pixelSize(), wide = high / unitShape(nullptr);
        if (high != s_pages.high || wide != s_pages.wide)
        {
            s_pages.high = high;
            s_pages.wide = wide;
            ++s_pages.made;
            const int side = 600.0 / high > 1250.0 ? 2048 : 1024;
            for (Page& one : s_pages.all)
                one.sheet.reset(new Sheet((std::max)(side, one.sheet->side())));
        }
        if (m_made == s_pages.made)
            return;
        m_made = s_pages.made;
        FT_Set_Char_Size(m_face, static_cast<FT_F26Dot6>(m_size / wide * 64.0 + 0.5), static_cast<FT_F26Dot6>(m_size / high * 64.0 + 0.5), 72, 72);
        forgetLetters();
        // Those of English at once, unless they are as large as a headline: of such a one only some are ever seen.
        const double dots = 110.0 * (m_size / wide * 0.7 + 2.0) * (m_size / high * 1.1 + 2.0);
        m_page = m_page < s_pages.all.size() ? m_page : s_pages.all.empty() ? pageFor((std::min)(dots, 1.0e6), 0) : s_pages.all.size() - 1;
        for (int code = 32; code < 127 && dots < 5.0e5; ++code)
            letterOf(code);
    }
    void forgetLetters()
    {
        m_first.assign(256, Letter());
        m_more.clear();
    }
    const Letter& letterOf(int code)
    {
        Letter& letter = code < 256 ? m_first[static_cast<size_t>(code)] : m_more[code];
        if (letter.there)
            return letter;
        letter = Letter();
        letter.there = true;
        if (FT_Load_Char(m_face, static_cast<FT_ULong>(code), FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT))
            return letter;
        const FT_GlyphSlot slot = m_face->glyph;
        const int          width = static_cast<int>(slot->bitmap.width), height = static_cast<int>(slot->bitmap.rows);
        letter.advance = slot->linearHoriAdvance / 65536.0;
        if (!width || !height || (std::max)(width, height) + 2 * kEdge + 8 > 4096)
            return letter;
        int x = 0, y = 0;
        if (!s_pages.all[m_page].sheet->room(width + 2 * kEdge, height + 2 * kEdge, x, y))
        {
            // Full: all letters of this font go on in another one, so that its words stay in one picture. What is drawn out of the old one stays right.
            const Letter own = letter;
            const size_t before = m_page;
            m_page = before + 1 < s_pages.all.size() && s_pages.all[before + 1].sheet->room(width + 2 * kEdge, height + 2 * kEdge, x, y) ? before + 1 : s_pages.all.size();
            if (m_page == s_pages.all.size())
            {
                m_page = pageFor(0.0, (std::max)(width, height) + 2 * kEdge);
                if (!s_pages.all[m_page].sheet->room(width + 2 * kEdge, height + 2 * kEdge, x, y))
                {
                    m_page = before;
                    return letter;
                }
            }
            m_made = s_pages.made;
            forgetLetters();
            Letter& again = code < 256 ? m_first[static_cast<size_t>(code)] : m_more[code];
            again = own;
            return keep(again, slot, x, y);
        }
        return keep(letter, slot, x, y);
    }
    const Letter& keep(Letter& letter, FT_GlyphSlot slot, int x, int y)
    {
        const int width = static_cast<int>(slot->bitmap.width), height = static_cast<int>(slot->bitmap.rows);
        letter.x = x;
        letter.y = y;
        letter.width = width + 2 * kEdge;
        letter.height = height + 2 * kEdge;
        letter.left = slot->bitmap_left - kEdge;
        letter.top = static_cast<int>(m_face->size->metrics.ascender / 64) - slot->bitmap_top - kEdge;
        s_pages.all[m_page].sheet->put(x + kEdge, y + kEdge, width, height, slot->bitmap.buffer, slot->bitmap.pitch);
        return letter;
    }

    double                     m_size;
    std::vector<unsigned char> m_file;
    FT_Face                    m_face = nullptr;
    unsigned                   m_made = 0;
    size_t                     m_page = 0;
    std::vector<Letter>        m_first;                         // codes below 256
    std::map<int, Letter>      m_more;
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

geom::IMemeTexture* lettersWithWhite(float& u, float& v)
{
    if (s_pages.now >= s_pages.all.size())
        return nullptr;
    Page& page = s_pages.all[s_pages.now];
    u = v = 0.5f * Sheet::kWhite / page.sheet->side();
    return pictureOf(page);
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
geom::IMemeTexture* lettersWithWhite(float&, float&) { return nullptr; }
} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif

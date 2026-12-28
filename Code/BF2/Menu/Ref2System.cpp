// Path [INFERRED], class descriptor at BF2.exe 0x935348 attests
// dice::hfe::menu::Ref2System. Client-PE recovery; no dedicated ELF counterpart.
#include "Ref2System.h"
#if !DEDICATED
#include "../Math/Mat4.h"
#include "../Core/ClassManager.h"
#include "../Core/Ids.h"
#include "../Core/SettingsRepostitory.h"
#include "../GeomMisc/MenuRend/HudScreenFit.h"
#include "../GeomMisc/MenuRend/IQuadDrawer.h"
#include "../RendMisc/IRenderer.h"
#include "../RendMisc/IRenderView.h"
#include "../External/BFMeme/FileIStream.h"
#include "../External/BFMeme/FileOStream.h"
#include "../External/BFMeme/DynamicIndexPointer.h"
#include "../External/BFMeme/InputNodeVisitors.h"
#include "../External/BFMeme/Style.h"
#include "../External/BFMeme/TransformNode.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../IO/File/FileManager.h"
#include "Font.h"
#include "HudWidescreen.h"
#include "HudExtended/HudFont.h"
#include "HudExtended/HudPictures.h"
#include "HudExtended/HudQuad.h"
#include <cstdlib>
#include <cstring>
#include <new>
#include "../Core/MsvcCrtCompat.h"   // [CHOSEN, not recovered] _splitpath outside MSVC

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace menu {
namespace {
// PE table 0x93527C, storage A20F68, guard A20F78 and counter A20F64. The
// factory at 0x7AF110 supplies the two zero dimensions used by retail.
class Ref2SystemTypeDescriptor final : public meme::TypeDescriptor
{
public:
    Ref2SystemTypeDescriptor() : meme::TypeDescriptor("dice::hfe::menu::Ref2System") {}
    // BF2.exe 0x007AD4C0
    meme::TypeDescriptor* getBaseType() override { return meme::System::getClassType(); }
    // BF2.exe 0x007AF110
    meme::RuntimeObject* create() override
    {
        void* allocation = ::operator new(sizeof(Ref2System));
        return allocation ? new(allocation) Ref2System(0.0f, 0.0f) : nullptr;
    }
    const char* getDescription() override { return nullptr; }
    // BF2.exe 0x007AD4D0
    void addInstance() override { ++instanceCount; }
    // BF2.exe 0x007AD4E0
    void removeInstance() override { --instanceCount; }
    // BF2.exe 0x007AD4F0
    int getInstanceCount() override { return instanceCount; }
    // BF2.exe 0x007AD500
    unsigned int getInstanceSize() override { return sizeof(Ref2System); } // 7AD500, retail 0x690
private:
    static int instanceCount;
};
int Ref2SystemTypeDescriptor::instanceCount = 0;
#if defined(_M_IX86)
static_assert(sizeof(Ref2SystemTypeDescriptor) == 16,
              "Ref2System metadata stores its counter separately");
#endif

// A20F78 is a plain dword whose bit zero is set before construction. Retail has no lock and no
// exception rollback here; avoid the compiler's C++11 thread-safe function-static guard.
alignas(Ref2SystemTypeDescriptor) unsigned char ref2SystemTypeStorage[sizeof(Ref2SystemTypeDescriptor)] = {};
unsigned int ref2SystemTypeGuard = 0;

Ref2SystemTypeDescriptor* ref2SystemTypeDescriptor()
{
    return reinterpret_cast<Ref2SystemTypeDescriptor*>(ref2SystemTypeStorage);
}

void destroyRef2SystemTypeDescriptor()
{
    ref2SystemTypeDescriptor()->~Ref2SystemTypeDescriptor();
}

// Client A20F7C, native map. A local cache hit does not add a reference;
// first use by another Ref2System does. close7AEF10 must share this cache.
std::map<std::string, Font*> sharedFonts;
}

// BF2.exe 0x007D3760
int Ref2OutputStream::write(const void* buffer, int count)
{
    // Retail constructs a NUL-terminated string, then destroys it. The count
    // does not bound that read, and is returned unchanged; no console call.
    const std::string text(static_cast<const char*>(buffer));
    return count;
}

// BF2.exe 0x007AF010
Ref2System::Ref2System(float width, float height)
    : meme::System(width, height), m_textureList(nullptr)
{
    // The embedded OStream is default-constructed. Neither the blank texture,
    // input-state table nor renderView is initialized at 0x7AF010.
    for (unsigned int i = 0; i != 4; ++i)
    {
        io::GameInput& input = m_inputs[i];
        input.mappingFlags = 0;
        input.dword0 = 0;
        input.dword1 = 0;
        input.flag = 0;
        std::memset(input.inputs, 0, sizeof(input.inputs));
        // +139..+13F remain untouched, including alignment padding.
    }
    m_renderHeight = height;
    m_previousRenderView = nullptr;
    m_renderer = nullptr;
    m_renderWidth = width;
    m_field684 = nullptr;
    m_textureFlags = false;
    m_field68c = 0;
}

// only +684 is released here. The map destroys its strings/nodes,
// not its Font* payloads. Fonts/textures/renderView belong to separate close.
// BF2.exe 0x007AEEB0
Ref2System::~Ref2System()
{
    hud::widescreen::detach(this);
    if (m_field684)
        m_field684->release();
}

// BF2.exe 0x007AD870
meme::TypeDescriptor* Ref2System::getType()
{
    if ((ref2SystemTypeGuard & 1u) == 0)
    {
        ref2SystemTypeGuard |= 1u;
        new(ref2SystemTypeStorage) Ref2SystemTypeDescriptor;
        std::atexit(&destroyRef2SystemTypeDescriptor);
    }
    return ref2SystemTypeDescriptor();
}

// BF2.exe 0x007AD030
bool Ref2System::init() // 7AD030, retain the base result without early-out
{
    const bool result = System::init();
    loadFont("BF1942.font");
    m_renderView = classManager->createInstance(820301u, 820201u, nullptr);
    m_renderer = classManager->getSingleton(std::string("Renderer"));
    std::memset(m_inputStates, 0, sizeof(m_inputStates));
    meme::createObject(this, m_field020, meme::DynamicIndexPointer::getClassType());
    m_blankTexture = static_cast<geom::IMemeTexture*>(classManager->createInstance(
        geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr));
    m_blankTexture->setTexture("", "", 0); // No allocation-result guard in retail.
    return result;
}
// BF2.exe 0x007AEF10
bool Ref2System::close()
{
    hud::widescreen::detach(this);
    const bool result = System::close();
    m_renderView->release();
    if (m_textureList) m_textureList->release(); // Only the head; no chain walk here.
    m_blankTexture->release();
    for (const auto& entry : m_fonts) {
        Font* font = entry.second;
        if (--font->referenceCount() == 0) delete font;
        else if (font->referenceCount() == 1) {
            sharedFonts.erase(entry.first); // Retail removes the equal-key range.
            if (--font->referenceCount() == 0) delete font;
        }
    }
    // Shipped code does not clear the local map or any released resource field.
    // The zero-on-first-decrement arm also leaves the global cache entry intact.
    return result;
}

unsigned int Ref2System::getObjectSize() { return sizeof(Ref2System); }
// BF2.exe 0x007AD360
void Ref2System::setInput(const io::GameInput& input, int user)
{
    if (user >= 0 && user < 4)
        std::memcpy(&m_inputs[user], &input, sizeof(input)); // Includes native320-byte padding.
}
void Ref2System::setSize(float, float) {} // 5A59F0, shipped empty override
// BF2.exe 0x007AD410
void Ref2System::sizeChanged(const float* oldSize, const float* newSize)
{
    if (newSize[0] != oldSize[0] || newSize[1] != oldSize[1]) {
        m_renderWidth = newSize[0];
        m_renderHeight = newSize[1];
    }
}
namespace {
// [CHOSEN, not recovered] GeomMisc/MenuRend/HudScreenFit.h
geom::screenfit::Plain* plainQuads()
{
    geom::IQuadDrawer* const drawer = static_cast<geom::IQuadDrawer*>(classManager->getSingleton(std::string("QuadDrawer")));
    return drawer ? static_cast<geom::screenfit::Plain*>(drawer->queryInterface(geom::screenfit::kPlainQuery)) : nullptr;
}
}
void Ref2System::refreshHudLayout()
{
    // [CHOSEN, not recovered] Issue #33: sample the active pixel viewport before HUD input/layout.
    if (hud::widescreen::attached(this)) {
        dx9rend::IRenderView* view = static_cast<dx9rend::IRenderer*>(m_renderer)->getRenderView();
        if (view) {
            const float* viewport = view->getViewport();
            const geom::screenfit::Plain* const plain = plainQuads();
            hud::widescreen::updateViewport(this, viewport[2], viewport[3], plain ? plain->zone : 0.0f, plain && plain->read > 0.0f);
        }
        static_cast<dx9rend::IRenderView*>(m_renderView)->setOrthoWidth(hud::widescreen::width(this));
    }
}
float Ref2System::hudUnitsPerScreenPixel()
{
    dx9rend::IRenderView* screen = static_cast<dx9rend::IRenderer*>(m_renderer)->getRenderView();
    dx9rend::IRenderView* canvas = static_cast<dx9rend::IRenderView*>(m_renderView);
    if (!screen || !canvas) return 0.0f;
    const float* viewport = screen->getViewport();
    const float pixels = viewport ? viewport[3] : 0.0f;
    const float units = canvas->getOrthoHeight();
    if (!(pixels > 0.0f) || !(units > 0.0f)) return 0.0f;      // also rejects NaN
    return units / pixels;
}
// BF2.exe 0x007AD100
bool Ref2System::update(float delta) // only strictly greater than one resets
{
    refreshHudLayout();
    if (delta > 1.0f) delta = 0.0f;
    return System::update(delta);
}

// BF2.exe 0x007AD8B0.
bool Ref2System::preUpdate(float delta) // 7AD8B0..7AE6A3, all instructions read
{
    // [INFERRED] Repeat-setting names. A long tick emits one event with the accumulated repeat count.
    // Intermediate states are rounded to float before conversion.
    const float repeatThreshold = 3.0f;
    const float repeatRate = 10.0f;
    for (int user = 0; user < 4; ++user) {
        io::GameInput& input = m_inputs[user];
        float* states = m_inputStates[user];
        const auto updateInput = [&](io::GameInputMap mapping, int stateIndex,
                                     int eventCode, bool repeats) {
            float& state = states[stateIndex];
            if ((input.mappingFlags & (1ULL << mapping)) && input.inputs[mapping] > 0.5f) {
                if (state == 0.0f) {
                    state = 1.0f;
                    // System82A2D0 loads+20 then tail-calls this guarded wrapper.
                    // Reload the pointer for every event; return values are ignored.
                    pointerEvent1(eventCode, user + 1, 1);
                } else if (repeats) {
                    const int previous = static_cast<int>(state);
                    state = repeatRate * delta + state;
                    const int current = static_cast<int>(state);
                    if (current > repeatThreshold && previous != current) {
                        const int count = static_cast<int>(state - (repeatThreshold - 1.0f));
                        pointerEvent1(eventCode, user + 1, count);
                    }
                }
            } else if (state != 0.0f) {
                state = 0.0f;
                // System82A2E0 has the matching pointerEvent2 tail-call.
                pointerEvent2(eventCode, user + 1);
            }
        };
        // Retail order is neither input-enum nor state-index order. Slot9 is
        // untouched. Back and Cancel deliberately share event code3.
        updateInput(io::GIOk,             0,  1, false);
        updateInput(io::GIAltOk,          1, 21, false);
        updateInput(io::GIEnter,          2, 18, true);
        updateInput(io::GITab,            3, 16, true);
        updateInput(io::GICancel,         4,  3, true);
        updateInput(io::GIUp,            8,  6, true);
        updateInput(io::GIDown,          7,  8, true);
        updateInput(io::GIPageUp,       14, 11, true);
        updateInput(io::GIPageDown,     15, 12, true);
        updateInput(io::GIMouseWheelUp, 10, 19, true);
        updateInput(io::GIMouseWheelDown,11,20, true);
        updateInput(io::GILeft,          5,  5, true);
        updateInput(io::GIRight,         6,  7, true);
        updateInput(io::GIDelete,       12, 14, true);
        updateInput(io::GIBack,         13,  3, true);
    }
    return true; // Explicit mov al,1 at7AE69A; no InputManager poll occurs here.
}

// BF2.exe 0x007AD120
bool Ref2System::paint() { return System::paint(); }
meme::OStream* Ref2System::getOutputStream() { return &m_output; }
// BF2.exe 0x007AD510
meme::IStream* Ref2System::createInputStream(const char* name)
{
    std::string path;
    if (io::fileManager->fileExists(std::string(name))) path = name;
    else {
        path = std::string("menu/") + name;
        if (!io::fileManager->fileExists(path)) return nullptr;
    }
    void* storage = ::operator new(sizeof(meme::FileIStream));
    return storage ? new(storage) meme::FileIStream(path.c_str()) : nullptr;
}

// BF2.exe 0x007AD630
meme::OStream* Ref2System::createOutputStream(const char* name)
{
    const std::string path = std::string("menu/") + name;
    void* storage = ::operator new(sizeof(meme::FileOStream));
    return storage ? new(storage) meme::FileOStream(path.c_str()) : nullptr;
}

// BF2.exe 0x007AE850
bool Ref2System::drawCharacter(int character, meme::FontHandle handle, meme::Quad* quad)
{
    Font* font = reinterpret_cast<Font*>(handle);
    if (!font) {
        if (m_fonts.empty()) return false;
        font = m_fonts.begin()->second;
    }
    return font->drawCharacter(character, quad);
}
// BF2.exe 0x007AE880
bool Ref2System::getGlyphMetrics(int character, meme::FontHandle handle, meme::GlyphMetrics* out)
{
    Font* font = reinterpret_cast<Font*>(handle);
    if (!font) font = m_fonts.begin()->second; // Shipped missing empty-map guard.
    return font->getGlyphMetrics(character, out);
}
// BF2.exe 0x007AE8B0
float Ref2System::getKerning(int previous, int current, meme::FontHandle handle)
{
    Font* font = reinterpret_cast<Font*>(handle);
    if (!font) font = m_fonts.begin()->second;
    return font->getKerning(previous, current);
}
// BF2.exe 0x007AE8E0
float Ref2System::getFontHeight(meme::FontHandle handle)
{
    Font* font = reinterpret_cast<Font*>(handle);
    if (!font) font = m_fonts.begin()->second;
    return font->getHeight();
}
// BF2.exe 0x007AD150
const char* Ref2System::getFontName(meme::FontHandle handle)
{ return handle ? reinterpret_cast<Font*>(handle)->getName() : nullptr; }

// BF2.exe 0x007AEBB0
meme::FontHandle Ref2System::loadFont(const char* name)
{
    const auto own = m_fonts.find(std::string(name));
    if (own != m_fonts.end()) return reinterpret_cast<meme::FontHandle>(own->second);
    const auto shared = sharedFonts.find(std::string(name));
    Font* font;
    if (shared != sharedFonts.end()) {
        font = shared->second;
        m_fonts.insert(std::make_pair(shared->first, font));
    } else {
        font = loadFontFile(name);
        if (!font) {
            char filename[260], extension[32];
            _splitpath(name, nullptr, nullptr, filename, extension);
            std::string path("Fonts\\");
            path += settings->stringGet("GSLanguage", "") + "\\";
            path += filename;
            path += extension;
            font = loadFontFile(path.c_str());
            if (!font) return 0;
        }
        m_fonts.insert(std::make_pair(std::string(name), font));
        sharedFonts.insert(std::make_pair(std::string(name), font));
    }
    ++font->referenceCount();
    return reinterpret_cast<meme::FontHandle>(font);
}

// BF2.exe 0x007AD180
bool Ref2System::drawTexture(meme::TextureHandle texture, meme::Quad* request)
{
    if (texture) {
        geom::IMemeTexture* object = reinterpret_cast<geom::IMemeTexture*>(texture);
        float piece[4];
        if (hud::extended::pieceOf(*request, piece))    // [CHOSEN, not recovered] docs/hud-extended.md: no quad of 2005 has one
            return object->drawUV(request, piece[0], piece[1], piece[2], piece[3]);
        return object->drawOther(object, request);
    }
    // [CHOSEN, not recovered] docs/hud-extended.md. A line or a panel, which no quad of 2005 is: not out of the white picture of the menu below, but out of the
    // one of the letters around it. It is as white there, and all of them go to the card together.
    if (hud::extended::keepsColours(*request) && !request->texture2) {
        float u, v;
        if (geom::IMemeTexture* const letters = hud::extended::lettersWithWhite(u, v)) {
            const hud::extended::Uncut whole(*request);
            return letters->drawUV(request, u, v, u, v);
        }
    }
    if (m_field054) {
        geom::IMemeTexture* object = reinterpret_cast<geom::IMemeTexture*>(m_field054);
        return object->drawOther(object, request);
    }
    return m_blankTexture->drawOther(nullptr, request);
}
// BF2.exe 0x007AD240
meme::TextureHandle Ref2System::loadTexture(const char* name, bool menuPath)
{
    const std::string instead = hud::extended::pictureInstead(name);    // [CHOSEN, not recovered] docs/hud-extended.md, setGameTexture: empty without a line of the mod
    if (!instead.empty()) {
        name = instead.c_str();
        menuPath = true;
    }
    geom::IMemeTexture* texture = m_textureList;
    while (texture) {
        if (!_stricmp(texture->getName(), name)) break;
        texture = static_cast<geom::IMemeTexture*>(texture->getUserObject());
    }
    if (!texture) {
        texture = static_cast<geom::IMemeTexture*>(classManager->createInstance(
            geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr));
        texture->setTexture(name, menuPath ? "Menu/HUD/Texture/" : "", m_textureFlags);
        texture->setUserObject(m_textureList);
        m_textureList = texture;
    }
    return reinterpret_cast<meme::TextureHandle>(texture);
}
// [CHOSEN, not recovered] docs/hud-extended.md, setGameTexture: whoever holds the handle of a picture that is loaded already keeps it, and sees the other file.
void Ref2System::showInstead()
{
    for (geom::IMemeTexture* texture = m_textureList; texture; texture = static_cast<geom::IMemeTexture*>(texture->getUserObject())) {
        const std::string file = hud::extended::pictureInstead(texture->getName());
        if (file.empty() || !_stricmp(texture->getName(), file.c_str())) continue;
        texture->releaseTexture();
        texture->setTexture(file.c_str(), "Menu/HUD/Texture/", m_textureFlags);
    }
}
// BF2.exe 0x007AD1D0
void Ref2System::releaseTexture(meme::TextureHandle handle)
{
    if (!handle) return;
    geom::IMemeTexture* texture = reinterpret_cast<geom::IMemeTexture*>(handle);
    geom::IMemeTexture* previous = nullptr;
    geom::IMemeTexture* current = m_textureList;
    while (current && current != texture) {
        previous = current;
        current = static_cast<geom::IMemeTexture*>(current->getUserObject());
    }
    if (!current) return;
    if (previous) previous->setUserObject(texture->getUserObject());
    else m_textureList = static_cast<geom::IMemeTexture*>(texture->getUserObject());
    texture->releaseTexture();
    texture->setUserObject(nullptr);
    texture->release();
}
// BF2.exe 0x007AD2E0
const char* Ref2System::getTextureName(meme::TextureHandle handle)
{
    return handle ? reinterpret_cast<geom::IMemeTexture*>(handle)->getName() : nullptr;
}
// BF2.exe 0x007AD330
float Ref2System::getTextureWidth(meme::TextureHandle handle) // 7AD330, signed integer conversion
{
    return handle ? static_cast<float>(reinterpret_cast<geom::IMemeTexture*>(handle)->getPixelWidth()) : 0.0f;
}
// BF2.exe 0x007AD300
float Ref2System::getTextureHeight(meme::TextureHandle handle)
{
    return handle ? static_cast<float>(reinterpret_cast<geom::IMemeTexture*>(handle)->getPixelHeight()) : 0.0f;
}

// Repeated retail calls retained; issue #33 optionally widens the 800x600 projection.
// BF2.exe 0x007AD450
void Ref2System::prepareRenderView()
{
    static_cast<dx9rend::IRenderView*>(m_renderView)->setProjectionMode(1);
    static_cast<dx9rend::IRenderView*>(m_renderView)->setNearPlane(0.01f);
    static_cast<dx9rend::IRenderView*>(m_renderView)->setFarPlane(1.0f);
    static_cast<dx9rend::IRenderView*>(m_renderView)->setOrthoWidth(hud::widescreen::width(this));
    if (geom::screenfit::Plain* const plain = plainQuads())    // [CHOSEN, not recovered] openbf2.hud.zone
        plain->wide = hud::widescreen::spread(this);
    static_cast<dx9rend::IRenderView*>(m_renderView)->setOrthoHeight(600.0f);
    m_previousRenderView = static_cast<dx9rend::IRenderer*>(m_renderer)->getRenderView();
}

// 0x7AD6D0 calls 0x6D9990, the client's setRotateXDeg. The complete identity
// setup precedes that helper even though the helper writes identity again.
// BF2.exe 0x007AD6D0
void Ref2System::prepareViewMatrix()
{
    Mat4 matrix = {{ 1, 0, 0, 0, 0, 1, 0, 0,
                     0, 0, 1, 0, 0, 0, 0, 1 }};
    setRotateXDeg(matrix, 180.0f);
    matrix.m[14] += 0.02f;
    static_cast<dx9rend::IRenderView*>(m_renderView)->setViewMatrix(matrix.m);
}

// BF2.exe 0x007AE6B0
void Ref2System::beginPaint()
{
    refreshHudLayout();
    prepareRenderView();
    prepareViewMatrix();
    static_cast<dx9rend::IRenderer*>(m_renderer)->setRenderView(m_renderView);
    geom::IQuadDrawer* drawer = static_cast<geom::IQuadDrawer*>(
        classManager->getSingleton(std::string("QuadDrawer")));
    drawer->beginFrame();
    drawer->resetState();
}
// BF2.exe 0x007AD3B0
void Ref2System::endPaint()
{
    geom::IQuadDrawer* drawer = static_cast<geom::IQuadDrawer*>(
        classManager->getSingleton(std::string("QuadDrawer")));
    drawer->flush();
    drawer->endFrame();
    static_cast<dx9rend::IRenderer*>(m_renderer)->setRenderView(m_previousRenderView);
}

// ---- [CHOSEN, not recovered] docs/pages.md, addHudNode
namespace {

// All that has a size below a node, as edges; not its own neighbours, which hang on the same list.
void edgesOf(meme::Node* node, float x, float y, bool alone, int depth, float* edges, bool& any)
{
    for (int many = 0; node && depth < 48 && many < 4096; ++many)
    {
        float left = x, top = y;
        if (meme::TransformNode* const placed = dynamic_cast<meme::TransformNode*>(node))
        {
            const Vec2 &at = placed->getPosition(), &size = placed->getSize();
            left += at.x;
            top += at.y;
            if (size.x > 0.0f && size.y > 0.0f)
            {
                edges[0] = any && edges[0] < left ? edges[0] : left;
                edges[1] = any && edges[1] < top ? edges[1] : top;
                edges[2] = any && edges[2] > left + size.x ? edges[2] : left + size.x;
                edges[3] = any && edges[3] > top + size.y ? edges[3] : top + size.y;
                any = true;
            }
        }
        for (int i = 1; i < node->getChildCount(); ++i)         // 0 is the next one of the list
            edgesOf(node->getChild(i), left, top, false, depth + 1, edges, any);
        node = alone ? nullptr : node->getChild(0);
    }
}

// For as long as this lives, nothing follows the node in the list that it hangs on.
struct Unlinked
{
    explicit Unlinked(meme::Node* node) : m_node(node), m_next(node->getChild(0)) { node->setChild(0, nullptr); }
    ~Unlinked() { m_node->setChild(0, m_next); }
    meme::Node* m_node;
    meme::Node* m_next;
};

} // anonymous namespace

bool Ref2System::groupArea(meme::Node* group, meme::Rect& area)
{
    // What the mod has given a size has that one: a text or a picture in it may well reach farther.
    if (meme::TransformNode* const placed = dynamic_cast<meme::TransformNode*>(group))
        if (placed->getSize().x > 0.0f && placed->getSize().y > 0.0f)
        {
            area = meme::Rect{ placed->getPosition().x, placed->getPosition().y, placed->getSize().x, placed->getSize().y, 0.0f };
            return true;
        }
    float edges[4] = {};
    bool any = false;
    edgesOf(group, 0.0f, 0.0f, true, 0, edges, any);
    area = meme::Rect{ edges[0], edges[1], edges[2] - edges[0], edges[3] - edges[1], 0.0f };
    return any;
}

// Where the whole HUD would have to begin for the group to lie in the rectangle, once everything is `scale` times as large. A unit is as wide as
// it is high here, whatever the mod's shader and the shape of the screen make of it in the HUD.
bool Ref2System::placeGroup(meme::Node* group, const float* screen, meme::Rect& bounds, float& scale, float& unitsX, float& unitsY)
{
    meme::Rect area;
    dx9rend::IRenderView* const view = static_cast<dx9rend::IRenderer*>(m_renderer)->getRenderView();
    const float* const viewport = view ? view->getViewport() : nullptr;
    if (!group || !viewport || !(viewport[2] > 0.0f) || !(viewport[3] > 0.0f) || !(screen[2] > 1.0f) || !(screen[3] > 1.0f) || !groupArea(group, area))
        return false;
    const float height = 600.0f, width = height * viewport[2] / viewport[3];
    unitsX = unitsY = height / viewport[3];
    const float across = screen[2] * unitsX / area.width, down = screen[3] * unitsY / area.height;
    scale = across < down ? across : down;
    bounds = meme::Rect{ (screen[0] * unitsX - 0.5f * width) / scale - area.x, (screen[1] * unitsY - 0.5f * height) / scale - area.y, m_width, m_height, 0.0f };
    return scale > 0.01f;
}

void Ref2System::paintDots(meme::Node* group, int width, int height)
{
    dx9rend::IRenderView* const view = static_cast<dx9rend::IRenderView*>(m_renderView);
    geom::IQuadDrawer* const drawer = static_cast<geom::IQuadDrawer*>(classManager->getSingleton(std::string("QuadDrawer")));
    geom::screenfit::Plain* const plain = static_cast<geom::screenfit::Plain*>(drawer->queryInterface(geom::screenfit::kPlainQuery));
    prepareRenderView();
    view->setOrthoWidth(width * (plain ? plain->squeeze : 1.0f));
    view->setOrthoHeight(static_cast<float>(height));
    prepareViewMatrix();
    static_cast<dx9rend::IRenderer*>(m_renderer)->setRenderView(m_renderView);
    if (plain)
        plain->on = true;
    drawer->beginFrame();
    drawer->resetState();
    {
        const Unlinked alone(group);
        const meme::Rect bounds = { -0.5f * width, -0.5f * height, m_width, m_height, 0.0f };
        meme::RenderContext context = { nullptr, nullptr, 0, 1, 0, 1, 1 };       // as System::paint
        group->paint(this, &m_interactionState, &bounds, nullptr, &context);
    }
    endPaint();
    if (plain)
        plain->on = false;
    view->setOrthoWidth(hud::widescreen::width(this));
    view->setOrthoHeight(600.0f);
}

bool Ref2System::paintGroup(meme::Node* group, const float* screen)
{
    meme::Rect bounds;
    float scale = 1.0f, unitsX = 1.0f, unitsY = 1.0f;
    if (!placeGroup(group, screen, bounds, scale, unitsX, unitsY))
        return false;
    dx9rend::IRenderView* const view = static_cast<dx9rend::IRenderView*>(m_renderView);
    geom::IQuadDrawer* const drawer = static_cast<geom::IQuadDrawer*>(classManager->getSingleton(std::string("QuadDrawer")));
    geom::screenfit::Plain* const plain = static_cast<geom::screenfit::Plain*>(drawer->queryInterface(geom::screenfit::kPlainQuery));
    const float* const viewport = static_cast<dx9rend::IRenderer*>(m_renderer)->getRenderView()->getViewport();
    const float width = 600.0f * viewport[2] / viewport[3] * (plain ? plain->squeeze : 1.0f);
    prepareRenderView();
    view->setOrthoWidth(width / scale);
    view->setOrthoHeight(600.0f / scale);
    prepareViewMatrix();
    static_cast<dx9rend::IRenderer*>(m_renderer)->setRenderView(m_renderView);
    if (plain)
        plain->on = true;
    drawer->beginFrame();
    drawer->resetState();
    {
        const Unlinked alone(group);
        meme::RenderContext context = { nullptr, nullptr, 0, 1, 0, 1, 1 };       // as System::paint
        group->paint(this, &m_interactionState, &bounds, nullptr, &context);
    }
    endPaint();
    if (plain)
        plain->on = false;
    view->setOrthoWidth(hud::widescreen::width(this));
    view->setOrthoHeight(600.0f);
    return true;
}

void Ref2System::pointAtGroup(meme::Node* group, const float* screen, float x, float y, int button)
{
    meme::Rect bounds;
    float scale = 1.0f, unitsX = 1.0f, unitsY = 1.0f;
    if (!placeGroup(group, screen, bounds, scale, unitsX, unitsY))
        return;
    float* const pointer = getPointerPosition();
    const float before[2] = { pointer[0], pointer[1] };
    const float* const viewport = static_cast<dx9rend::IRenderer*>(m_renderer)->getRenderView()->getViewport();
    pointer[0] = (x * unitsX - 300.0f * viewport[2] / viewport[3]) / scale;
    pointer[1] = (y * unitsY - 300.0f) / scale;
    {
        const Unlinked alone(group);
        meme::NodeState state(1.0f, -2.0f, true);               // fully there and under the pointer, as the state of the system is
        group->update(this, &state, &bounds, 0.0f);             // which of its buttons is under the pointer
        meme::Node* first = group;
        if (button == 1)                                        // GIOk, as preUpdate and EventQueue send it
        {
            meme::PressStateNodeVisitor press;
            press.traverse(this, first, &bounds, &state);
            meme::Event1NodeVisitor visitor(1, 1, 1);
            visitor.traverse(this, first, &bounds, &state);
        }
        else if (button == 2)
        {
            meme::Event2NodeVisitor visitor(1, 1);
            visitor.traverse(this, first, &bounds, &state);
            meme::ReleaseStateNodeVisitor release;
            release.traverse(this, first, &bounds, &state);
        }
    }
    pointer[0] = before[0];
    pointer[1] = before[1];
}

static_assert(sizeof(io::GameInput) == 0x140, "BF2 client GameInput stride");

} } }
#endif

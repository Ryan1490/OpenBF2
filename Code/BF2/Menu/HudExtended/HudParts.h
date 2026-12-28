// [CHOSEN, not recovered] docs/hud-extended.md. A part of the HUD that a line of OpenBF2's hudBuilder is about, old or new: where it stands, how it moves and
// what colour it takes, worked out for each picture. The parts themselves stay those of the game; a stage around what is in one of them turns, sizes and
// colours everything that is drawn there, and the place comes through the filter that the wide HUD of the original game uses already.
#ifndef MENU_HUDEXTENDED_HUDPARTS_H
#define MENU_HUDEXTENDED_HUDPARTS_H
#if !DEDICATED

#include "HudAnimation.h"
#include "HudEvents.h"
#include "HudExpression.h"
#include "HudSounds.h"
#include "HudWarp.h"

#include "../../External/BFMeme/Data.h"
#include "../../External/BFMeme/Effect.h"
#include "../../External/BFMeme/EffectNode.h"
#include "../../External/BFMeme/Quad.h"
#include "../../External/BFMeme/Style.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace meme { class Bf2CullNode; class Node; class System; class TransformNode; }
namespace hfe {
namespace hud {
namespace extended {

class Part;
class Shape;

// What a condition of hudBuilder is to the game: a value like any other.
class ConditionData : public meme::Data
{
public:
    explicit ConditionData(std::unique_ptr<Expression> when) : m_when(std::move(when)) {}
    float getFloat(meme::System*) override;

private:
    std::unique_ptr<Expression> m_when;
};

// Words with variables in them, letter by letter as the painters of text ask for them.
class WordsData : public meme::Data
{
public:
    explicit WordsData(std::unique_ptr<Template> words, const Part* part = nullptr) : m_words(std::move(words)), m_part(part) {}
    int  getCharacter(meme::System*, int character) override;
    void type(double letters) { m_typed = letters; }
    void decode(double seconds) { m_decoded = seconds; }
    const std::string& last() const { return m_last; }
    void roll(double seconds) { m_words->roll(seconds); }

private:
    std::unique_ptr<Template> m_words;
    const Part*               m_part;                     // that they stand in
    std::string               m_last;
    std::vector<int>          m_letters;
    unsigned                  m_frame = 0;
    double                    m_typed = 0.0, m_since = 0.0, m_decoded = 0.0;
};

class StageEffect : public meme::Effect
{
public:
    explicit StageEffect(Part& part) : m_part(part) {}
    bool drawCharacter(meme::System*, int character, meme::FontHandle, int elementIndex, meme::Quad*, meme::RenderContext*) override;
    bool drawTexture(meme::System*, meme::TextureHandle, meme::Quad*, meme::RenderContext*) override;

private:
    Part& m_part;
};

class Stage : public meme::EffectNode
{
public:
    explicit Stage(Part& part) : meme::EffectNode(&m_own), m_part(part), m_own(part) {}
    void paint(meme::System*, const meme::NodeState*, const meme::Rect* bounds, const meme::Rect* clip, meme::RenderContext*) override;

private:
    Part&       m_part;
    StageEffect m_own;
};

// How a part is uncovered, as far as its Reveal says.
enum class Uncover { Left, Right, Up, Down, Middle, Fold, Scan, Iris, Dots, Count };
bool uncoverNamed(const std::string& name, Uncover& out);

// What a stage has drawn last, to show it again while its picture is frozen.
struct Shown
{
    meme::Quad          quad;
    meme::Rect          clip;
    meme::TextureHandle texture = 0;
    meme::FontHandle    font = 0;
    int                 letter = -1, element = 0;        // letter -1: a picture
    bool                clipped = false;
};

struct Edges { float left, right, top, bottom; };       // of the screen, in units of the HUD from its middle, as the game places its parts

struct Colour { float red = 1.0f, green = 1.0f, blue = 1.0f, alpha = 1.0f; };

class Part
{
public:
    Part(const std::string& name, meme::Node* node);
    ~Part();

    const std::string name;
    meme::Node* const node;                              // as hudBuilder has named it
    meme::TransformNode* place = nullptr;                // the same, when it has a place of its own

    struct Held
    {
        std::unique_ptr<Expression> value;
        Ease                        ease;
        bool                        eased = false, known = false;
        double                      last = 0.0;          // what it came to, as long as the part was not on its way out
    };
    Held   held[static_cast<int>(Property::Count)];
    Ease   colourEase[4];

    enum { Free = -1, Low, Middle, High, Whole };
    int    across = Free, down = Free;                   // the edge that its numbers count from
    std::string thing;                                   // or what it stands on in the world
    bool   thingAtEdge = false;
    bool   centred = false;                              // its line gave its middle, not its left top
    bool   whole = false;                                // all of the HUD is in it: here the player's own wishes count, how large it is, how clear, for which eyes
    bool   feels = false;                                // setNodeFeel: with all that is in it, it goes along with his head and with what hits him
    Part*  feeler = nullptr;                             // the one of those that this one is in; itself, when it is one
    double glass = 0.0, glassDark = 0.45, glassRadius = 6.0, glassBorder = 0.25;     // of the sheet behind it; 0: there is none
    double scaleX = 1.0, scaleY = 1.0, turned = 0.0, pivotX = 0.5, pivotY = 0.5;

    enum class Fit { None, Round, Fill, Stretch };
    Fit    fit = Fit::None;                              // of what is there for the whole screen: a sight, a gas mask
    double fitShape = 0.0;                               // how wide it is to be against its height; 0: as its picture is

    enum class Flow { None, Row, Column, Grid, Ring };
    Flow   flow = Flow::None;                            // of what is in it
    double gap = 0.0;
    int    columns = 1;
    Part*  within = nullptr;                             // the one whose flow it is in, and what that has given it
    double slotX = 0.0, slotY = 0.0;
    double stagger = 0.0, late = 0.0;                    // of what is in it; and its own

    struct Cue
    {
        Player                      player;
        const Event*                event = nullptr;
        unsigned                    seen = 0;
        std::unique_ptr<Expression> when;
        bool                        was = false;
    };
    std::vector<Cue> cues;
    struct Shake { const Event* event; double strength, seconds; };
    std::vector<Shake> shakes;
    Uncover way = Uncover::Left;
    int    pieces = 1;                                   // cut into so many, along its longer side
    double between = 0.0;                                // units from one to the next
    double waveHigh = 0.0, waveSeconds = 1.2;            // of its letters
    double reelSeconds = 0.0;                            // a digit that becomes another one runs through like that of a meter
    const Animation* in = nullptr;
    const Animation* out = nullptr;
    double sway = 0.0, swaySeconds = 0.2;

    int    tint = -1;                                    // colours of hudBuilder.createColor, which a palette can change; -1: none
    bool   graded = false;
    int    grades[4] = {};                               // left top, right top, right bottom, left bottom
    meme::TextureHandle mask = 0;                        // only what lies under it is seen; it stays when the part turns
    std::unique_ptr<Template> maskWords;                 // or which picture that is
    std::string               maskFile;
    Shape* shape = nullptr;                              // what is in it, when OpenBF2 draws that itself
    std::string screen;                                  // the texture of an object that it is shown on, in place of the HUD
    int    screenWide = 0, screenHigh = 0;               // dots
    bool              display = false;                    // for the screens of the world that name it: docs/screens.md
    int               zone[4] = { 0, 0, 0, 0 };          // of that texture: left, top, width, height; no width: all of it
    double            screenEach = 0.0, screenAt = -1.0; // seconds from one drawing of it to the next, and when the last one was
    unsigned due = 0;                                    // the picture in which it is to be shown there
    std::unique_ptr<Expression> warp[static_cast<int>(Warp::Count)];     // how strong each is
    std::unique_ptr<Expression> link;                    // what it shows comes over this: 0 to 100
    bool   linkWarp[static_cast<int>(Warp::Count)] = {}; // and is disturbed so

    void settle(meme::System* system);                   // its stage around all that is in it; again after each new line
    bool hidden(meme::System* system) const;
    // Its condition has ended and it is still seen, on its way out: until it is gone it shows what it showed last. A name that is there no longer would leave an
    // empty line for that moment, and "held" would turn to "taking".
    bool goes() const { return m_goes; }
    void solve();                                        // once a picture
    void put(meme::Rect& bounds);                        // the place of a part that has one
    void bend(meme::Quad& quad, meme::Rect& clip) const; // what is drawn in it
    void forget();
    void keep(const meme::Rect& bounds) { m_bounds = m_given = bounds; m_fitted = false; }
    const meme::Rect& bounds() const { return m_bounds; }
    const Pose&       pose() const { return m_pose; }
    const Warps&      warps() const { return m_warps; }
    bool              idle() const { return m_idle; }    // nothing that is drawn in it is changed now
    bool              tints() const { return m_tints; }  // only its colours are, all of it alike
    bool              direct() const { return m_direct; } // `bend` is all that happens to a quad in it: nothing is cut, disturbed or drawn twice
    void              tintOnly(meme::Quad& quad) const
    {
        for (meme::QuadCorner& corner : quad.corners)
        {
            corner.color.r *= m_tone.red;
            corner.color.g *= m_tone.green;
            corner.color.b *= m_tone.blue;
            corner.color.a *= m_tone.alpha;
        }
    }
    // Everything that this part does to a quad that is drawn in it: a picture, or a letter.
    void              draw(meme::System* system, meme::TextureHandle texture, const meme::Quad& given, bool letter, const std::function<void(meme::Quad&)>& onto);
    void              drawLetter(meme::System* system, int character, const meme::Quad& given, const std::function<void(int, meme::Quad&)>& onto);
    void              beginLetters() { m_letter = 0; }
    meme::Rect        area() const;                      // where all of it lies, in units from the middle of the screen
    bool              keepsPictures() const { return warp[static_cast<int>(Warp::Freeze)] || linkWarp[static_cast<int>(Warp::Freeze)]; }
    std::vector<Shown> frozen;
    unsigned          painted = 0;                       // the picture it was last seen in
    double            cost = 0.0;                        // seconds that painting it has taken, all in all, while that is counted
    meme::Bf2CullNode* cull() const { return m_cull; }
    float* bar() { return &m_bar; }
    const char** picture() { return &m_picture; }
    WordsData* words = nullptr;                          // of setTextNodeText
    PartSounds  sounds;
    std::string shows() const;                           // its words, how far it is filled or its picture: to hear that it has changed
    void   seen();                                       // it is painted now
    double since() const { return m_shown; }             // from when on
    void   unlink();
    bool   onScreen() const { return across != Free || fit != Fit::None || !thing.empty(); }   // its place counts from the true edges, not from those of a mod's own screen
    void   fitTo(meme::System* system, meme::TextureHandle texture, meme::Quad& quad);   // the quad of such a picture
    // What is drawn at the edge of a part that is kept round goes on to the edge of the screen: the black around a sight.
    void   prolong(meme::System* system, meme::TextureHandle texture, const meme::Quad& given, const meme::Quad& drawn, const std::function<void(meme::Quad&)>& onto) const;

private:
    double follow(Property property, double otherwise);
    double heldNow(Held& one);
    void   look();                                       // whether it goes, once a picture
    bool   has(Property property) const { return held[static_cast<int>(property)].value != nullptr; }
    void   flowAll();
    void   cover(meme::Quad& quad, meme::Rect& clip) const;
    void   uncover(const meme::Quad& given, const std::function<void(meme::Quad&)>& onto) const;
    void   gleam(const meme::Quad& given, const meme::Quad& drawn, bool letter, const std::function<void(meme::Quad&)>& onto) const;
    meme::Rect own() const;                              // its place, or that of what is in it, before it moves
    void   fitted(meme::Rect& bounds, double natural) const;             // a picture that is there for the whole screen
    bool       m_picture2005 = false, m_fitted = false;  // it is a picture, not a group; and its place in this paint is found
    meme::Rect m_given;                                  // the place that its line has given it

    std::unique_ptr<Stage> m_stage;
    meme::Bf2CullNode*     m_cull = nullptr;
    meme::Rect             m_bounds;
    Pose                   m_pose;
    Warps                  m_warps;
    Colour                 m_colour;
    unsigned               m_solved = 0, m_flowed = 0;
    double                 m_listWide = 0.0, m_listHigh = 0.0;   // of what stands in a row, a column or a grid now
    double                 m_shown = 0.0;                // since when it is seen without a break
    double                 m_slowYaw = 0.0, m_slowPitch = 0.0, m_swayed = -1.0;
    Ease                   m_worn, m_linked;             // how disturbed its link is, and whether there is one
    struct Reel { int now = 0, before = 0; double since = -1.0e9; };
    std::vector<Reel>      m_reels;                      // of its letters, in the order in which they are drawn
    int                    m_letter = 0;
    meme::Rect             m_content;                    // what is in a part without a place of its own
    bool                   m_gone = false;               // what it stands on is not there
    bool                   m_goes = false;
    unsigned               m_looked = 0;
    bool                   m_idle = false, m_tints = false, m_direct = false;
    double                 m_sine = 0.0, m_cosine = 1.0; // of its rotation
    Colour                 m_tone;                       // of `tintOnly`
    const char*            m_picture = "";
    float                  m_bar = 0.0f;                 // the filling of a bar, when it is worked out here
    std::vector<Part*>     m_inside;                     // in their order, when they stand by a flow or come one after the other
};

// All parts that a line of ours is about.
class Parts
{
public:
    Part* of(meme::System* system, const std::string& name);         // made if there is none; null: there is no such part in the HUD
    Part* find(const meme::Node* node) const;
    void  clear();
    void  settle(meme::System* system);
    void  unlink();                                       // the stages out of the tree
    void  forget();
    const std::vector<std::unique_ptr<Part>>& all() const { return m_all; }

private:
    size_t slotOf(const meme::Node* node) const;

    std::vector<std::unique_ptr<Part>>              m_all;
    std::vector<std::pair<const meme::Node*, Part*>> m_places;       // where the number of its node says, or right after it: asked for each node that is laid out
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDPARTS_H

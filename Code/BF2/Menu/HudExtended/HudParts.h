// [CHOSEN, not recovered] docs/hud-extended.md. A part of the HUD that a line of OpenBF2's hudBuilder is about, old or new: where it stands, how it moves and
// what colour it takes, worked out for each picture. The parts themselves stay those of the game; a stage around what is in one of them turns, sizes and
// colours everything that is drawn there, and the place comes through the filter that the wide HUD of the original game uses already.
#ifndef MENU_HUDEXTENDED_HUDPARTS_H
#define MENU_HUDEXTENDED_HUDPARTS_H
#if !DEDICATED

#include "HudAnimation.h"
#include "HudEvents.h"
#include "HudExpression.h"
#include "HudWarp.h"

#include "../../External/BFMeme/Data.h"
#include "../../External/BFMeme/Effect.h"
#include "../../External/BFMeme/EffectNode.h"
#include "../../External/BFMeme/Quad.h"
#include "../../External/BFMeme/Style.h"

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
    explicit WordsData(std::unique_ptr<Template> words) : m_words(std::move(words)) {}
    int  getCharacter(meme::System*, int character) override;
    void type(double letters) { m_typed = letters; }
    void roll(double seconds) { m_words->roll(seconds); }

private:
    std::unique_ptr<Template> m_words;
    std::string               m_last;
    std::vector<int>          m_letters;
    unsigned                  m_frame = 0;
    double                    m_typed = 0.0, m_since = 0.0;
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
        bool                        eased = false;
    };
    Held   held[static_cast<int>(Property::Count)];
    Ease   colourEase[4];

    enum { Free = -1, Low, Middle, High, Whole };
    int    across = Free, down = Free;                   // the edge that its numbers count from
    std::string thing;                                   // or what it stands on in the world
    bool   thingAtEdge = false;
    bool   centred = false;                              // its line gave its middle, not its left top
    double scaleX = 1.0, scaleY = 1.0, turned = 0.0, pivotX = 0.5, pivotY = 0.5;

    enum class Flow { None, Row, Column, Grid };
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
    const Animation* in = nullptr;
    const Animation* out = nullptr;
    double sway = 0.0, swaySeconds = 0.2;

    bool   tinted = false, graded = false;
    Colour tint, corners[4];                             // left top, right top, right bottom, left bottom
    meme::TextureHandle mask = 0;                        // only what lies under it is seen; it stays when the part turns
    Shape* shape = nullptr;                              // what is in it, when OpenBF2 draws that itself
    std::string screen;                                  // the texture of an object that it is shown on, in place of the HUD
    int    screenWide = 0, screenHigh = 0;               // dots
    unsigned due = 0;                                    // the picture in which it is to be shown there
    std::unique_ptr<Expression> warp[static_cast<int>(Warp::Count)];     // how strong each is
    std::unique_ptr<Expression> link;                    // what it shows comes over this: 0 to 100
    bool   linkWarp[static_cast<int>(Warp::Count)] = {}; // and is disturbed so

    void settle(meme::System* system);                   // its stage around all that is in it; again after each new line
    bool hidden(meme::System* system) const;
    void solve();                                        // once a picture
    void put(meme::Rect& bounds);                        // the place of a part that has one
    void bend(meme::Quad& quad, meme::Rect& clip) const; // what is drawn in it
    void forget();
    void keep(const meme::Rect& bounds) { m_bounds = bounds; }
    const meme::Rect& bounds() const { return m_bounds; }
    const Pose&       pose() const { return m_pose; }
    const Warps&      warps() const { return m_warps; }
    unsigned          painted = 0;                       // the picture it was last seen in
    double            cost = 0.0;                        // seconds that painting it has taken, all in all, while that is counted
    meme::Bf2CullNode* cull() const { return m_cull; }
    float* bar() { return &m_bar; }
    const char** picture() { return &m_picture; }
    WordsData* words = nullptr;                          // of setTextNodeText
    void   seen();                                       // it is painted now
    double since() const { return m_shown; }             // from when on
    void   unlink();
    bool   onScreen() const { return across != Free || !thing.empty(); }   // its place counts from the true edges, not from those of a mod's own screen

private:
    double follow(Property property, double otherwise);
    bool   has(Property property) const { return held[static_cast<int>(property)].value != nullptr; }
    void   flowAll();
    void   cover(meme::Quad& quad, meme::Rect& clip) const;

    std::unique_ptr<Stage> m_stage;
    meme::Bf2CullNode*     m_cull = nullptr;
    meme::Rect             m_bounds;
    Pose                   m_pose;
    Warps                  m_warps;
    Colour                 m_colour;
    unsigned               m_solved = 0, m_flowed = 0;
    double                 m_shown = 0.0;                // since when it is seen without a break
    double                 m_slowYaw = 0.0, m_slowPitch = 0.0, m_swayed = -1.0;
    Ease                   m_worn, m_linked;             // how disturbed its link is, and whether there is one
    meme::Rect             m_content;                    // what is in a part without a place of its own
    bool                   m_gone = false;               // what it stands on is not there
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
    std::vector<std::unique_ptr<Part>>              m_all;
    std::vector<std::pair<const meme::Node*, Part*>> m_places;       // by node, in order: looked through for each part that is drawn
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDPARTS_H

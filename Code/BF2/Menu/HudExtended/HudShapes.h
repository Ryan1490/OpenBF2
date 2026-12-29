// [CHOSEN, not recovered] docs/hud-extended.md. The parts of the HUD that OpenBF2 draws itself: rings, lines, courses of a value, pictures of a sheet. Each is a node
// like a picture of 2005, in a place of its own: all lines of hudBuilder about a part are about these too.
#ifndef MENU_HUDEXTENDED_HUDSHAPES_H
#define MENU_HUDEXTENDED_HUDSHAPES_H
#if !DEDICATED

#include "HudParts.h"
#include "HudStrokes.h"

#include "../../External/BFMeme/Node.h"

#include <initializer_list>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

class Shape : public meme::Node
{
public:
    explicit Shape(const std::string& name) : m_name(name) {}
    meme::TypeDescriptor* getType() override { return getClassType(); }
    static meme::TypeDescriptor* getClassType();
    unsigned int getObjectSize() override { return sizeof(Shape); }
    const char*  getName() override { return m_name.c_str(); }
    bool         setName(const char* name) override { return m_name = name ? name : "", true; }
    bool         slot_0x24() override { return true; }                  // it has a name
    void         paintSelf(meme::System*, const meme::NodeState*, const meme::Rect* bounds, const meme::Rect* clip, meme::RenderContext*) override;

    Part* part = nullptr;

protected:
    virtual void draw(const meme::Rect& bounds) = 0;
    Brush        brush(const Colour& colour);                           // onto the HUD, with the colour of its line of setNodeColor
    void         show(meme::TextureHandle texture, meme::Quad& quad);
    // Most shapes stay as they are from one picture to the next. True: all that it depends on is as it was, and it has been shown again out of what was kept.
    // False: it has to be worked out, and what its brushes put down is kept.
    bool         again(std::initializer_list<double> look, const std::vector<Dot>* points = nullptr);

    std::string               m_name;
    std::vector<double>       m_look, m_asked;                          // what it depends on: of what is kept, and now
    std::vector<meme::Quad>   m_kept;
    bool                      m_keeps = false;
    meme::System*             m_system = nullptr;                       // while it is painted
    meme::RenderContext*      m_context = nullptr;
    const meme::Rect*         m_clip = nullptr;
    float                     m_depth = 0.0f;
};

class Ring : public Shape
{
public:
    explicit Ring(const std::string& name) : Shape(name) {}
    double thickness = 2.0, from = 0.0, to = 360.0, gap = 3.0;
    int    parts = 1;
    bool   valued = false, backed = false;
    int    back = 0;                                                    // a colour of hudBuilder.createColor

protected:
    void draw(const meme::Rect& bounds) override;
};

class Line : public Shape
{
public:
    explicit Line(const std::string& name) : Shape(name) {}
    double           thickness = 1.0, arrow = 0.0;
    std::vector<Dot> points;                                            // in units, as its lines have them
    meme::Rect       around() const;                                    // the place that they take

protected:
    void draw(const meme::Rect& bounds) override;
    std::vector<Dot> m_at;
};

class Graph : public Shape
{
public:
    explicit Graph(const std::string& name) : Shape(name) {}
    std::unique_ptr<Expression> value;
    double least = 0.0, most = 1.0, thickness = 1.5, filled = 0.0;
    Course course;

protected:
    void draw(const meme::Rect& bounds) override;
    std::vector<Dot> m_at;
};

// A sheet with round corners and a line around it.
class Panel : public Shape
{
public:
    explicit Panel(const std::string& name) : Shape(name) {}
    double radius = 4.0, thickness = 0.0;
    int    border = -1;                                                 // a colour of hudBuilder.createColor

protected:
    void draw(const meme::Rect& bounds) override;
};

// Four corners, or a whole frame when they are long enough to meet.
class Frame : public Shape
{
public:
    explicit Frame(const std::string& name) : Shape(name) {}
    double corner = 10.0, thickness = 1.0;

protected:
    void draw(const meme::Rect& bounds) override;
};

// A scale that runs past a mark in its middle: a heading, a speed, a height.
class Tape : public Shape
{
public:
    explicit Tape(const std::string& name) : Shape(name) {}
    std::unique_ptr<Expression> value;
    double      span = 90.0, step = 10.0, turn = 0.0, thickness = 1.0;    // how much of it is seen, from one long stroke to the next, and after how much it begins again
    int         between = 1;                                               // short strokes from one long one to the next
    std::string font = "fonts/RobotoCondensed-Regular.ttf:9";
    std::vector<std::string> names;                                        // of the long strokes within a turn, the first at 0; without them their numbers

protected:
    void draw(const meme::Rect& bounds) override;
    void write(const std::string& words, meme::FontHandle font, float x, float y, float seen);     // x: its middle, or its left when it stands upright
    std::vector<Dot> m_at;
};

// What a camera of the map or of his vehicle sees: Game/Cameras.
class CameraPicture : public Shape
{
public:
    explicit CameraPicture(const std::string& name) : Shape(name) {}
    std::unique_ptr<Template> camera;                                   // its name, words with variables in them

protected:
    void draw(const meme::Rect& bounds) override;
};

class Sprite : public Shape
{
public:
    explicit Sprite(const std::string& name) : Shape(name) {}
    meme::TextureHandle sheet = 0;
    int    columns = 1, rows = 1;
    double rate = 10.0;
    bool   once = false;

protected:
    void draw(const meme::Rect& bounds) override;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDSHAPES_H

// [CHOSEN, not recovered] See HudExtended.h. The commands that OpenBF2 adds to hudBuilder; none of them is recovered Battlefield 2 1.50.
#include "../../Core/ConsoleObjectMacro.h"

#include "HudExtended.h"
#if !DEDICATED
#include "HudAlerts.h"
#include "HudBook.h"
#include "HudFont.h"
#include "HudHits.h"
#include "HudModel.h"
#include "HudOverlay.h"
#include "HudPictures.h"
#include "HudRecord.h"
#include "HudShapes.h"
#include "HudValues.h"

#include "../BF2HudManager.h"
#include "../OwnSpawnPage.h"
#include "../Bf2BarNode.h"
#include "../Bf2CullNode.h"
#include "../Bf2HudBuilder.h"
#include "../Bf2MenuMapNode.h"
#include "../Bf2PictureNode.h"
#include "../Bf2TextNode.h"
#include "../Ref2System.h"
#include "../../External/BFMeme/AndData.h"
#include "../../External/BFMeme/Node.h"
#include "../../External/BFMeme/Style.h"
#include "../../External/BFMeme/System.h"
#include "../../External/BFMeme/TransformLayout.h"
#include "../../External/BFMeme/TransformNode.h"
#include "../../External/BFMeme/TypeDescriptor.h"
#include "../../Game/Combat/CombatEngine.h"
#include "../../Game/Cameras/CameraEngine.h"
#include "../../Game/Vision/VisionEngine.h"
#include "../../Game/GameClient/GunTurn.h"
#include "../../Game/Functions/ModLog.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/HudInformationLayer.h"
#include "../../Game/Squads/SquadEngine.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../Core/ClassManager.h"
#include "../../Core/IBase.h"
#include "../../GeomMisc/MenuRend/HudImage.h"
#include "../../Sound/BfSound.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <unordered_set>
#include <sstream>
#include <vector>

namespace dice {
namespace hfe {
extern ClassManager* classManager;
namespace hud {
namespace extended {

namespace {

struct Rule                                     // an event of the mod that comes when something becomes true
{
    Event*                      event;
    std::unique_ptr<Expression> when;
    bool                        was = false;
};

// What the HUD does to the whole picture (GeomMisc/MenuRend/HudImage.h).
enum class Veil { Curve, Glow, Fringe, Shadow, Sway, Blur, Grey, Heat, Dark, Drops, Dust, Tint, Count };

struct Palette
{
    std::string                     name;
    std::unique_ptr<Expression>     when;
    double                          fade = 0.3;
    std::map<int, Colour>           tones;
};

struct Warning
{
    std::string                 name;
    std::unique_ptr<Expression> when;
    std::unique_ptr<Template>   words;
    int                         colour = 0, gravity = 0;
    std::string                 sound;
    double                      every = 0.0;
};

struct Stand                                    // for a variable that nobody has made
{
    bool           flag = false;
    int            whole = 0;
    float          number = 0.0f;
    const char*    text = "";
    const wchar_t* wide = L"";
};

struct State
{
    Bf2HudBuilder*                                    builder = nullptr;
    meme::System*                                     system = nullptr;
    HudInformationLayer*                              layer = nullptr;
    const float*                                      yaw = nullptr;            // of the layer: his view
    const float*                                      pitch = nullptr;
    Clock                                             clock;
    Events                                            events;
    Parts                                             parts;
    std::vector<std::unique_ptr<Animation>>           animations;
    Animation*                                        animation = nullptr;      // the one that the next keys are for
    std::vector<Colour>                               colours, tones;           // as they are now, and as createColor has made them
    std::vector<Palette>                              palettes;
    int                                               pages = 0, page = 1;
    bool                                              away = false;             // the player has put the HUD away
    std::unordered_set<const meme::Node*>             corners, opened;          // parts that stand on their own, for `grown`; and those that cover the screen: what is in them does
    std::unordered_set<const meme::Node*>             single;                   // as large, but with no parts in it: a line of words
    bool                                              cornered = false;
    unsigned                                          rootsAt = ~0u;            // the lines that there were when kRoots were looked for last
    std::vector<Part*>                                sounding;                 // the parts with sounds
    float                                             growX = 0.0f, growY = 0.0f;                  // about this point the quads that come now grow
    bool                                              grows = false;
    std::map<std::string, int>                        colourNames;
    std::vector<Rule>                                 rules;
    std::map<std::string, std::unique_ptr<Stand>>     stands;
    std::vector<std::unique_ptr<meme::Data>>          kept;                     // values that nodes of the game hold and do not own
    Pictures                                          instead;                  // of setGameTexture
    std::string                                       mapPart;                  // of setMapNodePlace, and when
    const Part*                                       mapOf = nullptr;          // that part
    std::unique_ptr<Expression>                       mapWhen, killTexts;       // killTexts: of setKillTexts
    std::unique_ptr<Expression>                       signs[4];                 // of setNametagShowIf: players, orders, flags, things
    unsigned                                          signsHidden = 0;          // what the renderer was told last
    bool                                              mapThere = false, mapKnown = false;
    meme::Rect                                        mapArea = {};             // of that part when it was last seen
    Vec2                                              mapPlace, mapSize;        // where the lines of the game have put it
    Blows                                             blows;
    meme::TextureHandle                               crack = 0;
    float                                             shaken = 0.0f, falls = 0.0f;                 // what the server has shaken his view with last; how fast he fell
    double                                            fell = -1.0, told = -1.0;                    // when that was, and when the server has said last how he was hit
    unsigned                                          hurt = 0, vehicleHurt = 0, spawned = 0;      // the events, when they were last looked at
    std::unique_ptr<Expression>                       veils[static_cast<int>(Veil::Count)];
    int                                               tint = 0;                 // its colour
    bool                                              plain = false;                                // plainGlass()
    bool                                              veiled = false;                              // there is one of them
    bool                                              moves = false, quiet = false;                // a line moves parts of the HUD; and it has been said that none of them feels it
    struct Blowing { Hit hit; Blow blow; std::unique_ptr<Expression> strength; double seconds; };
    std::vector<Blowing>                              blowing;                                     // the lines of setHitEffect
    std::vector<Warning>                              warnings;
    Alerts                                            alerts;
    unsigned                                          alertTurns = 0;
    double                                            alertSaid = 0.0;
    meme::TransformBoundsFilter                       before = nullptr;
    bool                                              filtering = false, unsettled = false, lost = false;
    unsigned                                          said = 0;                 // lines of ours
    std::map<std::string, Model>                      models;
    Sheets                                            sheets;
    Model*                                            writing = nullptr;        // the one whose lines are being read
    std::string                                       within;                   // for a mistake: the model whose lines are carried out
    std::unique_ptr<Record>                           record;                   // the one that is kept now
    std::string                                       recordFile;
    double                                            recordBegun = 0.0, recordEnds = 0.0, recordNext = 0.0;
    std::unique_ptr<Record>                           replay;                   // the one that is played now
    double                                            replayBegun = 0.0;
    int                                               replayAt = -1;
    std::vector<unsigned>                             counts;                   // of the events, when the record last looked
    bool                                              costs = false, outlines = false;
    double                                            paintBegun = 0.0, painted = 0.0, worked = 0.0;      // seconds
    double                                            stages[4] = {};                                     // of `worked`: see kStages
    unsigned                                          pictures = 0;
    int                                               deep = 0;
} s;

std::string where() { return modlog::where() + s.within; }

std::string lowered(std::string text)
{
    for (char& one : text)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    return text;
}

template<class T> T* as(meme::Object* object)
{
    if (!object)
        return nullptr;
    meme::TypeDescriptor* const wanted = T::getClassType();
    for (meme::TypeDescriptor* type = object->getType(); type; type = type->getBaseType())
        if (type == wanted)
            return static_cast<T*>(object);
    return nullptr;
}

class GameNames : public Names
{
public:
    Source find(const std::string& name) const override
    {
        Source out;
        const auto colour = s.colourNames.find(lowered(name));
        Value      value;
        if (colour != s.colourNames.end())
        {
            out.kind = Source::Constant;
            out.fixed = colour->second;
        }
        else if (valueNamed(name, value))
        {
            out.at = value.at;
            out.kind = value.type == 'b' ? Source::Bool : value.type == 'i' ? Source::Int : value.type == 'f' ? Source::Float : value.type == 's' ? Source::Text : Source::WideText;
        }
        else if (const Event* const event = s.events.find(name))
        {
            out.at = &event->last;
            out.kind = Source::Event;
        }
        return out;
    }
    std::string meant(const std::string& name) const override
    {
        std::vector<std::string> all;
        for (const Value& one : values())
            all.push_back(one.name);
        for (const auto& one : s.events.all())
            all.push_back(one->name);
        for (const auto& one : s.colourNames)
            all.push_back(one.first);
        return nearest(name, all);
    }
} s_names;

// The place in a calculation where it stops making sense, for whoever has written it.
std::string pointed(const std::string& text, const std::string& error, int at)
{
    if (at <= 0 || at >= static_cast<int>(text.size()))
        return "\"" + text + "\": " + error;
    return "\"" + text + "\", at \"" + text.substr(static_cast<size_t>(at), 24) + "\": " + error;
}

std::unique_ptr<Expression> calculation(const std::string& text, std::string& complaint, bool words = false)
{
    std::string error;
    int         at = -1;
    std::unique_ptr<Expression> out = Expression::read(text, s_names, error, at, words);
    if (!out)
        complaint = pointed(text, error, at);
    return out;
}

std::unique_ptr<Template> wordsOfMod(const std::string& text, std::string& complaint)
{
    std::string error;
    int         at = -1;
    std::unique_ptr<Template> out = Template::read(text, s_names, error, at);
    if (!out)
        complaint = pointed(text, error, at);
    return out;
}

double real(const std::vector<std::string>& words, size_t i, double otherwise = 0.0)
{
    double out = otherwise;
    if (i < words.size() && !words[i].empty())
        number(words[i], out);
    return out;
}

Animation* animationNamed(const std::string& name)
{
    for (const std::unique_ptr<Animation>& one : s.animations)
        if (lowered(one->name) == lowered(name))
            return one.get();
    return nullptr;
}

bool colourOf(const std::string& name, Colour& out, std::string& complaint)
{
    const auto there = s.colourNames.find(lowered(name));
    if (there != s.colourNames.end())
    {
        out = s.colours[static_cast<size_t>(there->second)];
        return true;
    }
    std::vector<std::string> all;
    for (const auto& one : s.colourNames)
        all.push_back(one.first);
    const std::string meant = nearest(name, all);
    complaint = "there is no colour \"" + name + "\"" + (meant.empty() ? ": hudBuilder.createColor makes one" : "; is it \"" + meant + "\"?");
    return false;
}

void nameColour(const std::string& name, const Colour& colour)
{
    const auto there = s.colourNames.find(lowered(name));
    if (there != s.colourNames.end())
        s.colours[static_cast<size_t>(there->second)] = s.tones[static_cast<size_t>(there->second)] = colour;
    else
    {
        s.colourNames[lowered(name)] = static_cast<int>(s.colours.size());
        s.colours.push_back(colour);
        s.tones.push_back(colour);
    }
}

// Which colour that is, for whoever keeps it: a palette can change it later. -1 and a complaint: there is none.
int colourIndex(const std::string& name, std::string& complaint)
{
    Colour any;
    return colourOf(name, any, complaint) ? s.colourNames[lowered(name)] : -1;
}

void workPalettes(float delta)
{
    if (s.palettes.empty())
        return;
    const Palette* now = nullptr;
    for (const Palette& one : s.palettes)
        if (!one.when || one.when->isTrue(s.clock))
            now = &one;
    static double s_fade = 0.3;
    if (now)
        s_fade = now->fade;
    const float part = s_fade <= 0.0 ? 1.0f : static_cast<float>(1.0 - std::exp(-3.0 * delta / s_fade));
    for (size_t i = 0; i < s.colours.size(); ++i)
    {
        const Colour* to = &s.tones[i];
        if (now)
        {
            const auto tone = now->tones.find(static_cast<int>(i));
            if (tone != now->tones.end())
                to = &tone->second;
        }
        Colour& is = s.colours[i];
        for (float Colour::*of : { &Colour::red, &Colour::green, &Colour::blue, &Colour::alpha })
            is.*of = std::fabs(to->*of - is.*of) < 0.002f ? to->*of : is.*of + (to->*of - is.*of) * part;
    }
}

// Every line of a script while a model is written down.
bool taken(const std::string& line)
{
    const auto stop = [] {
        s.writing = nullptr;
        io::scriptLineTaken = nullptr;
    };
    if (!s.writing || io::mainConsole->getWorkingFile() != s.writing->file)
    {
        if (s.writing)
            modlog::wrong("HUD: %s(%d): the model \"%s\" has no hudBuilder.endModel", s.writing->file.c_str(), s.writing->line, s.writing->name.c_str());
        stop();
        return false;
    }
    const size_t      from = line.find_first_not_of(" \t");
    const std::string word = from == std::string::npos ? std::string() : lowered(line.substr(from, line.find_first_of(" \t", from) - from));
    if (word == "hudbuilder.endmodel")
        stop();
    else if (word == "hudbuilder.beginmodel")
        modlog::wrong("HUD: %s: a model within a model: \"%s\" has no hudBuilder.endModel yet", modlog::where().c_str(), s.writing->name.c_str());
    else if (!word.empty() && word != "rem")
        s.writing->lines.push_back(line);
    return true;
}

// Colour=White, or the name of a sheet of hudBuilder.addModelValues.
bool valuesOf(const std::vector<std::string>& words, size_t from, Values& into, std::string& complaint)
{
    for (size_t i = from; i < words.size(); ++i)
        if (!s.sheets.read(words[i], into))
        {
            const std::string meant = nearest(words[i], s.sheets.names());
            return complaint = "\"" + words[i] + "\" is no value, Colour=White is one, and no sheet of hudBuilder.addModelValues" + (meant.empty() ? "" : "; is it \"" + meant + "\"?"), false;
        }
    return true;
}

bool beginModel(const std::vector<std::string>& words, std::string& complaint)
{
    const std::string file = io::mainConsole->getWorkingFile();
    if (file.empty())
        return complaint = "a model is written in a file", false;
    Model model;
    model.name = words[0];
    model.file = file;
    const std::string at = modlog::where();
    const size_t      mark = at.find_last_of('(');
    model.line = mark == std::string::npos ? 0 : std::atoi(at.c_str() + mark + 1);
    if (!valuesOf(words, 1, model.values, complaint))
        return false;
    Model& there = s.models[lowered(words[0])];
    there = model;
    s.writing = &there;
    io::scriptLineTaken = &taken;
    return true;
}

const Model* modelNamed(const std::string& name, std::string& complaint)
{
    const auto there = s.models.find(lowered(name));
    if (there != s.models.end())
        return &there->second;
    std::vector<std::string> all;
    for (const auto& one : s.models)
        all.push_back(one.second.name);
    const std::string meant = nearest(name, all);
    complaint = "there is no model \"" + name + "\"" + (meant.empty() ? ": hudBuilder.beginModel begins one" : "; is it \"" + meant + "\"?");
    return nullptr;
}

// A group by that name, and in it what the lines of the model make. X, Y, Width and Height are its place; without a size it is as large as what is in it.
bool placeModel(const std::string& parent, const std::string& name, const Model& model, Values own, std::string& complaint)
{
    if (s.deep >= 8)
        return complaint = "\"" + model.name + "\" lies eight models deep: does it contain itself?", false;
    own.emplace_back("Name", name);
    own.emplace_back("Parent", parent);
    const auto number_ = [&](const char* what) {
        const std::string* value = valueOf(own, what);
        if (!value)
            value = valueOf(model.values, what);
        double out = 0.0;
        if (value)
            number(*value, out);
        return static_cast<float>(out);
    };
    s.lost = false;
    if (!s.builder->createTransformNode(parent, name, 0, 0, 0, 0))
        return s.lost || (complaint = "\"" + name + "\" could not be made in \"" + parent + "\"", false);
    Part* const part = s.parts.of(s.system, name);
    part->place->getPosition() = Vec2{ number_("X"), number_("Y") };
    std::vector<std::string> unknown;
    const std::string        text = filledIn(model, own, unknown);
    const std::string        before = s.within;
    s.within = ", in the model \"" + model.name + "\" of " + model.file + "(" + std::to_string(model.line) + ")";
    for (const std::string& one : unknown)
        modlog::wrong("HUD: %s: there is no value $%s", where().c_str(), one.c_str());
    ++s.deep;
    io::mainConsole->runText(text);
    --s.deep;
    s.within = before;
    Vec2 size = { number_("Width"), number_("Height") };
    if (size.x <= 0.0f || size.y <= 0.0f)
    {
        Vec2 far = { 0.0f, 0.0f };
        for (meme::Node* at = part->node->getChild(1); at; at = at->getChild(0))
            if (meme::TransformNode* const inner = as<meme::TransformNode>(at))
            {
                far.x = std::max(far.x, inner->getPosition().x + inner->getSize().x);
                far.y = std::max(far.y, inner->getPosition().y + inner->getSize().y);
            }
        size = Vec2{ size.x > 0.0f ? size.x : far.x, size.y > 0.0f ? size.y : far.y };
    }
    part->place->getSize() = size;
    s.lost = false;
    return s.unsettled = s.builder->setActiveObject(parent, name);
}

bool repeatModel(const std::vector<std::string>& words, std::string& complaint)
{
    const std::string  parent = words[0], name = words[1];
    const Model* const model = modelNamed(words[2], complaint);
    if (!model)
        return false;
    const struct { const char* name; const char* item; int most; } lists[] = { { "squad", "Mate", 5 }, { "seats", "Seat", 8 }, { "weapons", "Weapon", 9 }, { "flags", "Flag", 16 },
                                                                              { "contacts", "Contact", 8 }, { "marks", "Mark", 8 }, { "visions", "Vision", 9 }, { "kills", "Kill", 6 } };
    std::string                 item;
    std::unique_ptr<Expression> many;
    int                         most = 0;
    for (const auto& list : lists)
        if (lowered(words[3]) == list.name)
        {
            item = list.item;
            most = list.most;
        }
    if (item.empty())
    {
        many = calculation(words[3], complaint);
        if (!many)
            return false;
        most = many->fixed() ? static_cast<int>(many->value(s.clock)) : 10;
    }
    if (words.size() > 4)
        most = std::min(item.empty() ? 64 : most, static_cast<int>(real(words, 4)));
    if (most < 1 || most > 64)
        return complaint = "it is there 1 to 64 times", false;
    s.lost = false;
    if (!s.builder->createTransformNode(parent, name, 0, 0, 0, 0))
        return s.lost || (complaint = "\"" + name + "\" could not be made in \"" + parent + "\"", false);
    for (int i = 1; i <= most; ++i)
    {
        const std::string number = std::to_string(i), own = name + "_" + number;
        Values            values;
        values.emplace_back("Index", number);
        values.emplace_back("Count", std::to_string(most));
        values.emplace_back("Item", item + number);
        if (!placeModel(name, own, *model, values, complaint))
            return false;
        if (!item.empty() || !many->fixed())
        {
            std::unique_ptr<Expression> when = calculation(item.empty() ? "(" + words[3] + ") >= " + number : item + number + "Show", complaint);
            if (!when)
                return false;
            s.kept.emplace_back(new ConditionData(std::move(when)));
            if (!s.builder->showBy(s.kept.back().get()))
                return complaint = "\"" + own + "\" could not be shown", false;
        }
    }
    s.lost = false;
    if (!s.builder->setActiveObject(parent, name))
        return false;
    Part* const all = s.parts.of(s.system, name);
    all->flow = Part::Flow::Column;                          // until a setNodeLayout says otherwise
    all->gap = 2.0;
    return s.unsettled = true;
}

// The bar that this part is, if it is one, and its words, if they are words.
meme::Bf2BarNode*     barOf(const Part& part) { return as<meme::Bf2BarNode>(s.system->findNamedObject((part.name + "BarNode").c_str())); }
meme::Bf2PictureNode* pictureOf(const Part& part) { return as<meme::Bf2PictureNode>(s.system->findNamedObject((part.name + "PictureNode").c_str())); }
meme::Bf2TextNode*    textOf(const Part& part) { return as<meme::Bf2TextNode>(s.system->findNamedObject((part.name + "TextNode").c_str())); }

bool isBar(Part& part, std::string& complaint)
{
    if (Ring* const ring = dynamic_cast<Ring*>(part.shape))
        return ring->valued = true;
    meme::Bf2BarNode* const bar = barOf(part);
    if (bar)
        bar->setValueBindingForHud(part.bar());
    else
        complaint = "only a bar and a ring have a Value; \"" + part.name + "\" is neither";
    return bar != nullptr;
}

meme::TextureHandle pictureNamed(const std::string& file) { return s.system->loadTexture(file.c_str(), true); }

bool pictureThere(const std::string& file) { return io::fileManager && io::fileManager->fileExists("Menu/HUD/Texture/" + file); }

// Whatever ending the mod has written, or none: as the renderer looks for it (TextureManager.cpp).
bool anyPictureThere(const std::string& file)
{
    const std::string name = Pictures::plain(file);
    return pictureThere(name + ".dds") || pictureThere(name + ".tga") || pictureThere(name + ".png");
}

// In place of a picture whose name the program has fixed. What is loaded already changes too: a level can say it as well as the HUD.
bool gamePicture(const std::string& name, const std::string& file, std::string& complaint)
{
    const bool folder = !file.empty() && (file.back() == '/' || file.back() == '\\');
    std::string own = file;
    if (!folder)
    {
        own = Pictures::plain(file) + ".dds";
        if (!pictureThere(own))
            return complaint = "there is no Menu/HUD/Texture/" + own + ": the picture of the game stays", false;
    }
    if (!s.instead.put(name, own))
        return complaint = "a folder stands for a folder, a picture for a picture: / at the end of both, or of neither", false;
    static_cast<menu::Ref2System*>(s.system)->showInstead();
    return true;
}

// A part that OpenBF2 draws itself, by its first line.
bool drawn(const std::string& command, const std::vector<std::string>& words, std::string& complaint)
{
    const std::string &parent = words[0], &name = words[1];
    const float        x = static_cast<float>(real(words, 2)), y = static_cast<float>(real(words, 3)), a = static_cast<float>(real(words, 4)), b = static_cast<float>(real(words, 5));
    meme::Rect         place = { x, y, a, b, 0.0f };
    Shape*             shape = nullptr;
    if (command == "createRingNode")
    {
        Ring* const ring = new Ring(name + "RingNode");
        ring->thickness = std::max(0.0f, b);
        place = meme::Rect{ x - a, y - a, 2.0f * a, 2.0f * a, 0.0f };
        shape = ring;
    }
    else if (command == "createLineNode")
    {
        Line* const line = new Line(name + "LineNode");
        line->points = { Dot{ x, y }, Dot{ a, b } };
        line->thickness = std::max(0.0, real(words, 6, 1.0));
        place = line->around();
        shape = line;
    }
    else if (command == "createGraphNode")
        shape = new Graph(name + "GraphNode");
    else if (command == "createPanelNode")
    {
        Panel* const panel = new Panel(name + "PanelNode");
        panel->radius = std::max(0.0, real(words, 6, 4.0));
        shape = panel;
    }
    else if (command == "createFrameNode")
    {
        Frame* const frame = new Frame(name + "FrameNode");
        frame->corner = std::max(0.0, real(words, 6, 10.0));
        frame->thickness = std::max(0.0, real(words, 7, 1.0));
        shape = frame;
    }
    else if (command == "createTapeNode")
        shape = new Tape(name + "TapeNode");
    else if (command == "createCameraNode")
    {
        CameraPicture* const picture = new CameraPicture(name + "CameraNode");
        if (words.size() > 6 && !(picture->camera = wordsOfMod(words[6], complaint)))
        {
            delete picture;
            return false;
        }
        shape = picture;
    }
    else
        shape = new Sprite(name + "SpriteNode");
    s.lost = false;
    if (!s.builder->createShapeNode(parent, name, shape, place.x, place.y, place.width, place.height))
        return s.lost || (complaint = "\"" + name + "\" could not be made in \"" + parent + "\"", false);
    Part* const part = s.parts.of(s.system, name);
    part->shape = shape;
    part->centred = command == "createRingNode";
    shape->part = part;
    return s.unsettled = true;
}

template<class T> T* shapeOf(Part& part, const char* what, std::string& complaint)
{
    T* const shape = dynamic_cast<T*>(part.shape);
    if (!shape)
        complaint = "\"" + part.name + "\" is no " + what;
    return shape;
}

// Lines about one of those.
bool shaped(Part& part, const std::string& command, const std::vector<std::string>& words, std::string& complaint)
{
    if (command.compare(0, 11, "setRingNode") == 0)
    {
        Ring* const ring = shapeOf<Ring>(part, "ring", complaint);
        if (!ring)
            return false;
        if (command == "setRingNodeArc")
        {
            ring->from = real(words, 0);
            ring->to = real(words, 1);
        }
        else if (command == "setRingNodeParts")
        {
            ring->parts = std::max(1, std::min(120, static_cast<int>(real(words, 0, 1.0))));
            ring->gap = std::max(0.0, real(words, 1, 3.0));
        }
        else if (command == "setRingNodeThickness")
            ring->thickness = std::max(0.0, real(words, 0));
        else if (command == "setRingNodeBack")
            return ring->backed = (ring->back = colourIndex(words[0], complaint)) >= 0;
        else
        {
            std::unique_ptr<Expression> value = calculation(words[0], complaint);
            if (!value)
                return false;
            part.held[static_cast<int>(Property::Value)].value = std::move(value);
            ring->valued = true;
        }
        return true;
    }
    if (command == "addLineNodePoint" || command == "setLineNodeArrow")
    {
        Line* const line = shapeOf<Line>(part, "line", complaint);
        if (!line)
            return false;
        if (command == "setLineNodeArrow")
            return line->arrow = std::max(0.0, real(words, 0)), true;
        line->points.push_back(Dot{ real(words, 0), real(words, 1) });
        const meme::Rect place = line->around();
        part.place->getPosition() = Vec2{ place.x, place.y };
        part.place->getSize() = Vec2{ place.width, place.height };
        return true;
    }
    if (command == "setPanelNodeBorder")
    {
        Panel* const panel = shapeOf<Panel>(part, "panel", complaint);
        if (!panel || (panel->border = colourIndex(words[0], complaint)) < 0)
            return false;
        panel->thickness = std::max(0.0, real(words, 1, 1.0));
        return true;
    }
    if (command == "setFrameNodeCorner")
    {
        Frame* const frame = shapeOf<Frame>(part, "frame", complaint);
        if (!frame)
            return false;
        frame->corner = std::max(0.0, real(words, 0));
        frame->thickness = std::max(0.0, real(words, 1, frame->thickness));
        return true;
    }
    if (command.compare(0, 11, "setTapeNode") == 0)
    {
        Tape* const tape = shapeOf<Tape>(part, "tape", complaint);
        if (!tape)
            return false;
        if (command == "setTapeNodeFont")
        {
            tape->font = words[0] + ":" + words[1];
            return isOutlineFont(tape->font) || (complaint = "the file of such a font ends in .ttf or .otf, and its size is above 0", false);
        }
        if (command == "setTapeNodeNames")
        {
            tape->names.clear();                    // one behind the other, or all of them between quotation marks: a line has no more than ten words
            for (const std::string& some : words)
            {
                std::istringstream all(some);
                for (std::string one; all >> one;)
                    tape->names.push_back(one);
            }
            return true;
        }
        if (command == "setTapeNodeStrokes")
        {
            tape->between = std::max(0, std::min(20, static_cast<int>(real(words, 0))));
            tape->thickness = std::max(0.0, real(words, 1, tape->thickness));
            return true;
        }
        std::unique_ptr<Expression> value = calculation(words[0], complaint);
        if (!value)
            return false;
        tape->value = std::move(value);
        tape->span = std::max(0.001, real(words, 1, 90.0));
        tape->step = std::max(0.001, real(words, 2, 10.0));
        tape->turn = std::max(0.0, real(words, 3));
        return true;
    }
    if (command == "setGraphNodeValue" || command == "setGraphNodeLine")
    {
        Graph* const graph = shapeOf<Graph>(part, "graph", complaint);
        if (!graph)
            return false;
        if (command == "setGraphNodeLine")
        {
            graph->thickness = std::max(0.0, real(words, 0));
            graph->filled = std::max(0.0, std::min(1.0, real(words, 1)));
            return true;
        }
        std::unique_ptr<Expression> value = calculation(words[0], complaint);
        if (!value)
            return false;
        graph->value = std::move(value);
        graph->least = real(words, 1);
        graph->most = real(words, 2);
        graph->course.set(std::max(0.1, real(words, 3, 5.0)), 96);
        return true;
    }
    Sprite* const sprite = shapeOf<Sprite>(part, "sprite", complaint);
    if (!sprite)
        return false;
    sprite->sheet = pictureNamed(words[0]);
    sprite->columns = std::max(1, static_cast<int>(real(words, 1, 1.0)));
    sprite->rows = std::max(1, static_cast<int>(real(words, 2, 1.0)));
    sprite->rate = std::max(0.0, real(words, 3));
    sprite->once = words.size() > 4 && lowered(words[4]) == "once";
    return true;
}

// Lines about a part: the one that the last create or setActiveObject has chosen.
bool about(Part& part, const std::string& command, const std::vector<std::string>& words, std::string& complaint)
{
    if (command == "setNodeShowIf")
    {
        std::unique_ptr<Expression> when = calculation(words[0], complaint);
        if (!when)
            return false;
        s.kept.emplace_back(new ConditionData(std::move(when)));
        meme::Data* const mine = s.kept.back().get();
        meme::Bf2CullNode* const cull = as<meme::Bf2CullNode>(s.system->findNamedObject((part.name + "CullNode").c_str()));
        if (!cull)
            return s.builder->showBy(mine);
        meme::Data* const before = cull->getDataForHud();
        if (!before)
            return cull->setDataForHud(mine);
        std::unique_ptr<meme::AndData> both(new meme::AndData(nullptr));
        both->setData(before, mine);
        cull->setDataForHud(both.get());
        s.kept.push_back(std::move(both));
        return true;
    }
    if (command == "setNodeLink")
    {
        std::unique_ptr<Expression> value = calculation(words[0], complaint);
        bool                        with[static_cast<int>(Warp::Count)] = {};
        for (size_t i = 1; i < words.size(); ++i)
        {
            Warp warp = Warp::Glitch;
            if (!warpNamed(words[i], warp))
                return complaint = "\"" + words[i] + "\" is no effect: " + warpNames(), false;
            with[static_cast<int>(warp)] = true;
        }
        if (!value)
            return false;
        if (words.size() < 2)
            with[static_cast<int>(Warp::Glitch)] = with[static_cast<int>(Warp::Scan)] = true;
        std::copy(with, with + static_cast<int>(Warp::Count), part.linkWarp);
        part.link = std::move(value);
        return true;
    }
    if (command == "setNodeValue")
    {
        Property property = Property::X;
        propertyNamed(words[0], property);
        if (property == Property::Picture)
        {
            meme::Bf2PictureNode* const picture = pictureOf(part);
            if (!picture)
                return complaint = "\"" + part.name + "\" is no picture", false;
            std::unique_ptr<Expression> which = calculation(words[1], complaint, true);
            if (!which)
                return false;
            if (!which->wordy())
                return complaint = "a picture is chosen by its name: \"AmmoLow ? 'Ingame/red.dds' : 'Ingame/white.dds'\"", false;
            part.held[static_cast<int>(property)].value = std::move(which);
            return picture->setTextureNameBindingForHud(part.picture());
        }
        std::unique_ptr<Expression> value = calculation(words[1], complaint);
        if (!value || (property == Property::Value && !isBar(part, complaint)))
            return false;
        part.held[static_cast<int>(property)].value = std::move(value);
        return true;
    }
    if (command == "setNodeEase")
    {
        Property property = Property::X;
        Curve    curve = Curve::Out;
        propertyNamed(words[0], property);
        if (words.size() > 2)
            curveNamed(words[2], curve);
        Part::Held& held = part.held[static_cast<int>(property)];
        if (!held.value && property == Property::Value)
        {
            // A bar that follows a variable already: the same, with an ease.
            meme::Bf2BarNode* const bar = barOf(part);
            if (!bar)
                return isBar(part, complaint);
            struct One : Names
            {
                const float* at;
                Source      find(const std::string&) const override { Source out; out.kind = Source::Float; out.at = at; return out; }
                std::string meant(const std::string&) const override { return std::string(); }
            } one;
            one.at = bar->getValueBindingForHud();
            std::string error;
            int         where = -1;
            held.value = Expression::read("Bar", one, error, where);
            isBar(part, complaint);
        }
        if (!held.value)
            return complaint = std::string(propertyName(property)) + " has no calculation yet: hudBuilder.setNodeValue " + propertyName(property) + " \"...\" comes first", false;
        held.eased = true;
        held.ease.set(real(words, 1), curve, real(words, 3));
        for (Ease& one : part.colourEase)
            if (property == Property::Color)
                one.set(real(words, 1), curve, real(words, 3));
        return true;
    }
    if (command == "setNodeAnchor")
    {
        const std::string across = lowered(words[0]), down = lowered(words[1]);
        part.across = across == "left" ? Part::Low : across == "center" ? Part::Middle : across == "right" ? Part::High : Part::Whole;
        part.down = down == "top" ? Part::Low : down == "middle" ? Part::Middle : down == "bottom" ? Part::High : Part::Whole;
        return true;
    }
    if (command == "setNodeFit")
    {
        const std::string how = lowered(words[0]);
        part.fit = how == "round" ? Part::Fit::Round : how == "fill" ? Part::Fit::Fill : how == "stretch" ? Part::Fit::Stretch : Part::Fit::None;
        part.fitShape = std::max(0.0, real(words, 1));
        return true;
    }
    if (command == "setNodeAnchorTo")
    {
        float x, y;
        bool  ahead;
        if (!part.place)
            return complaint = "\"" + part.name + "\" is a group without a place of its own: createTransformNode makes one that has", false;
        if (!thingAt(s.system, words[0], x, y, ahead) && !thingKnown(words[0]))
            return complaint = "there is no thing \"" + words[0] + "\": Mate1 to Mate5, Flag, Flag1 to Flag16, Contact1 to Contact8, Mark1 to Mark8, Order, Target, Missile, Ride, Nose, Way, Gun, Horizon", false;
        part.thing = words[0];
        part.thingAtEdge = words.size() > 1 && words[1] == "1";
        return true;
    }
    if (command == "setNodeScale")
    {
        part.scaleX = real(words, 0, 1.0);
        part.scaleY = real(words, 1, part.scaleX);
        return true;
    }
    if (command == "setNodeRotation")
        return part.turned = real(words, 0), true;
    if (command == "setNodePivot")
    {
        part.pivotX = real(words, 0, 0.5);
        part.pivotY = real(words, 1, 0.5);
        return true;
    }
    if (command == "setNodeLayout")
    {
        const std::string flow = lowered(words[0]);
        part.flow = flow == "row" ? Part::Flow::Row : flow == "column" ? Part::Flow::Column : flow == "grid" ? Part::Flow::Grid : flow == "ring" ? Part::Flow::Ring : Part::Flow::None;
        part.gap = real(words, 1);
        part.columns = std::max(1, static_cast<int>(real(words, 2, 1.0)));
        return true;
    }
    if (command == "playAnimationOn" || command == "playAnimationIf" || command == "setNodeInAnimation" || command == "setNodeOutAnimation")
    {
        Animation* const animation = animationNamed(words[0]);
        if (!animation)
        {
            std::vector<std::string> all;
            for (const std::unique_ptr<Animation>& one : s.animations)
                all.push_back(one->name);
            const std::string meant = nearest(words[0], all);
            return complaint = "there is no animation \"" + words[0] + "\"" + (meant.empty() ? ": hudBuilder.createAnimation makes one" : "; is it \"" + meant + "\"?"), false;
        }
        if (command == "setNodeInAnimation" || command == "setNodeOutAnimation")
        {
            const bool in = command == "setNodeInAnimation";
            (in ? part.in : part.out) = animation;
            if (in ? s.builder->setNodeInTime(static_cast<float>(animation->seconds)) : s.builder->setNodeOutTime(static_cast<float>(animation->seconds)))
                return true;
            return complaint = "\"" + part.name + "\" has nothing in it yet: this line comes behind the first part of the group, or behind hudBuilder.setNodeShowIf", false;
        }
        Part::Cue cue;
        cue.player = Player(animation);
        if (command == "playAnimationIf")
        {
            cue.when = calculation(words[1], complaint);
            if (!cue.when)
                return false;
        }
        else
        {
            cue.event = s.events.find(words[1]);
            if (!cue.event)
                return complaint = noEvent(words[1]), false;
            cue.seen = cue.event->count;
        }
        part.cues.push_back(std::move(cue));
        return true;
    }
    if (command == "addNodeSway")
    {
        part.sway = real(words, 0);
        part.swaySeconds = real(words, 1, 0.25);
        return true;
    }
    if (command == "addNodeShake")
    {
        Part::Shake shake = { s.events.find(words[0]), real(words, 1), std::max(0.02, real(words, 2, 0.35)) };
        if (!shake.event)
            return complaint = noEvent(words[0]), false;
        part.shakes.push_back(shake);
        return true;
    }
    if (command.compare(0, 12, "setNodeSound") == 0)
    {
        PartSounds& sounds = part.sounds;
        if (command == "setNodeSoundVolume" || command == "setNodeSoundPitch" || (command == "setNodeSoundPan" && lowered(words[0]) != "auto"))
        {
            std::unique_ptr<Expression> value = calculation(words[0], complaint);
            if (!value)
                return false;
            (command == "setNodeSoundVolume" ? sounds.volume : command == "setNodeSoundPitch" ? sounds.pitch : sounds.side) = std::move(value);
            return true;
        }
        if (command == "setNodeSoundPan")
            return sounds.sideOfPlace = true;
        if (command == "setNodeSoundGap")
            return sounds.gap = std::max(0.0, real(words, 0)), true;
        if (command == "setNodeSoundRank")
            return sounds.rank = std::max(0, std::min(100, static_cast<int>(real(words, 0)))), true;
        PartSounds::One one;
        one.sound = words[1];
        if (command == "setNodeSoundOn")
        {
            one.when = PartSounds::When::On;
            one.event = s.events.find(words[0]);
            if (!one.event)
                return complaint = noEvent(words[0]), false;
            one.seen = one.event->count;
        }
        else if (command == "setNodeSoundWhen")
        {
            one.when = PartSounds::When::While;
            one.is = calculation(words[0], complaint);
            if (!one.is)
                return false;
        }
        else
            one.when = lowered(words[0]) == "show" ? PartSounds::When::Show : lowered(words[0]) == "hide" ? PartSounds::When::Hide : PartSounds::When::Change;
        sounds.all.push_back(std::move(one));
        if (std::find(s.sounding.begin(), s.sounding.end(), &part) == s.sounding.end())
            s.sounding.push_back(&part);
        return true;
    }
    if (command == "setNodeGlass")
    {
        part.glass = std::max(0.0, std::min(1.0, real(words, 0, 1.0)));
        part.glassDark = std::max(0.0, std::min(1.0, real(words, 1, part.glassDark)));
        part.glassRadius = std::max(0.0, real(words, 2, part.glassRadius));
        part.glassBorder = std::max(0.0, std::min(1.0, real(words, 3, part.glassBorder)));
        return true;
    }
    if (command == "setNodeFeel")
        return part.feels = words.empty() || real(words, 0) != 0.0, true;
    if (command == "setNodeStagger")
        return part.stagger = std::max(0.0, real(words, 0)), true;
    if (command == "setNodeReveal")
    {
        if (!uncoverNamed(lowered(words[0]), part.way))
            return false;
        if (words.size() < 2)
            return true;
        std::unique_ptr<Expression> value = calculation(words[1], complaint);
        if (!value)
            return false;
        part.held[static_cast<int>(Property::Reveal)].value = std::move(value);
        return true;
    }
    if (command == "setNodePieces")
    {
        part.pieces = std::max(1, std::min(200, static_cast<int>(real(words, 0, 1.0))));
        part.between = std::max(0.0, real(words, 1, 1.0));
        return true;
    }
    if (command == "setTextNodeWave")
    {
        part.waveHigh = real(words, 0);
        part.waveSeconds = std::max(0.05, real(words, 1, 1.2));
        return true;
    }
    if (command == "setTextNodeReel")
        return part.reelSeconds = std::max(0.0, real(words, 0)), true;
    if (command == "setLayerNodeEffect")
    {
        Warp warp = Warp::Glitch;
        warpNamed(words[0], warp);
        std::unique_ptr<Expression> value = calculation(words[1], complaint);
        if (!value)
            return false;
        part.warp[static_cast<int>(warp)] = std::move(value);
        return true;
    }
    if (command == "setLayerNodeScreen")
    {
        const int wide = static_cast<int>(real(words, 1)), high = static_cast<int>(real(words, 2));
        if (wide < 8 || high < 8 || wide > 2048 || high > 2048)
            return complaint = "8 to 2048 dots", false;
        part.screen = words[0];
        part.screenWide = wide;
        part.screenHigh = high;
        return true;
    }
    if (command == "setLayerNodeDisplay")
        return part.display = true;
    if (command == "setCameraNodeName")
    {
        CameraPicture* const picture = shapeOf<CameraPicture>(part, "camera", complaint);
        std::unique_ptr<Template> name = picture ? wordsOfMod(words[0], complaint) : nullptr;
        if (!name)
            return false;
        picture->camera = std::move(name);
        return true;
    }
    if (command == "setLayerNodeZone")
    {
        if (part.screen.empty())
            return complaint = "hudBuilder.setLayerNodeScreen comes first", false;
        for (int i = 0; i < 4; ++i)
            part.zone[i] = static_cast<int>(real(words, static_cast<size_t>(i)));
        return part.zone[0] >= 0 && part.zone[1] >= 0 && part.zone[2] > 0 && part.zone[3] > 0 ? true : (complaint = "a zone has a width and a height", false);
    }
    if (command == "setLayerNodeRate")
        return part.screenEach = real(words, 0) > 0.0 ? 1.0 / real(words, 0) : 0.0, true;
    if (command == "setNodeMask")
    {
        part.mask = 0;
        part.maskFile.clear();
        part.maskWords = words[0].find('{') == std::string::npos ? nullptr : wordsOfMod(words[0], complaint);
        if (!complaint.empty())
            return false;
        if (!part.maskWords)
            part.mask = pictureNamed(words[0]);
        return true;
    }
    if (command == "setNodeTint")
        return (part.tint = colourIndex(words[0], complaint)) >= 0;
    if (command == "setNodeGradient")
    {
        if (words.size() == 3)
            return complaint = "two colours, from left to right, or four, one for each corner", false;
        int of[4];
        for (size_t i = 0; i < words.size(); ++i)
            if ((of[i] = colourIndex(words[i], complaint)) < 0)
                return false;
        part.grades[0] = of[0];
        part.grades[1] = of[1];
        part.grades[2] = words.size() == 4 ? of[2] : of[1];
        part.grades[3] = words.size() == 4 ? of[3] : of[0];
        return part.graded = true;
    }
    if (command == "setTextNodeText")
    {
        meme::Bf2TextNode* const text = textOf(part);
        if (!text)
            return complaint = "\"" + part.name + "\" has no words", false;
        std::unique_ptr<Template> words_ = wordsOfMod(words[0], complaint);
        if (!words_)
            return false;
        std::unique_ptr<WordsData> data(new WordsData(std::move(words_), &part));
        part.words = data.get();
        text->setStringDataForHud(data.get());
        s.kept.push_back(std::move(data));
        return true;
    }
    if (command == "setTextNodeFont")
    {
        meme::Bf2TextNode* const text = textOf(part);
        const std::string        name = words[0] + ":" + words[1];
        if (!text)
            return complaint = "\"" + part.name + "\" has no words", false;
        if (!isOutlineFont(name))
            return complaint = "the file of such a font ends in .ttf or .otf, and its size is above 0", false;
        const meme::FontHandle font = s.system->loadFont(name.c_str());
        if (!font)
            return complaint = "there is no font \"" + words[0] + "\"", false;
        if (!text->getStyleForHud())
            return s.builder->setTextNodeStyle(name, 2);
        text->getStyleForHud()->setFontForHud(font);
        return true;
    }
    if (command == "setTextNodeRoll" || command == "setTextNodeType" || command == "setTextNodeDecode")
    {
        if (!part.words)
            return complaint = "it is for words of hudBuilder.setTextNodeText, which comes first", false;
        if (command == "setTextNodeRoll")
            part.words->roll(real(words, 0));
        else if (command == "setTextNodeDecode")
            part.words->decode(real(words, 0));
        else
            part.words->type(real(words, 0));
        return true;
    }
    complaint = "hudBuilder." + command + " is not there yet";
    return false;
}

// --- tools for whoever makes a HUD ---

std::string recordPath(std::string name)
{
    for (char& one : name)
        if (std::string("\\/:*?\"<>|").find(one) != std::string::npos || static_cast<unsigned char>(one) < 32)
            one = '_';
    if (name.size() < 4 || lowered(name.substr(name.size() - 4)) != ".txt")
        name += ".txt";
    return recordsFolder() + name;
}

bool beginRecord(double seconds, const std::string& name, std::string& answer)
{
    s.record.reset(new Record);
    for (const Value& one : values())
    {
        Record::Track track;
        track.name = one.name;
        track.type = one.type;
        s.record->tracks.push_back(track);
    }
    s.recordFile = recordPath(name.empty() ? "hud" : name);
    s.recordBegun = s.recordNext = s.clock.now;
    s.recordEnds = s.clock.now + seconds;
    s.counts.clear();
    answer = formatted(seconds, 'f', 0, 1, false, false) + " s of all variables, into " + s.recordFile + "\n";
    return true;
}

void keepRecord()
{
    if (!s.record || s.clock.now < s.recordNext)
        return;
    s.recordNext = s.clock.now + 1.0 / 30.0;
    std::vector<std::string> now, events;
    const std::vector<Value> all = values();
    size_t                   at = 0;
    for (const Record::Track& track : s.record->tracks)                     // a variable that comes later is none of this record
    {
        while (at < all.size() && all[at].name != track.name)
            ++at;
        now.push_back(at < all.size() ? plain(all[at]) : std::string());
        if (at >= all.size())
            at = 0;
    }
    size_t i = 0;
    for (const auto& one : s.events.all())
    {
        if (i < s.counts.size() && s.counts[i] != one->count)
            events.push_back(one->name);
        if (i >= s.counts.size())
            s.counts.push_back(one->count);
        s.counts[i++] = one->count;
    }
    s.record->add(s.clock.now - s.recordBegun, now, events);
    if (s.clock.now < s.recordEnds)
        return;
    const std::string text = s.record->text();
    if (std::FILE* const file = std::fopen(s.recordFile.c_str(), "wb"))
    {
        std::fwrite(text.data(), 1, text.size(), file);
        std::fclose(file);
        modlog::note("HUD: " + std::to_string(s.record->moments.size()) + " moments are kept in " + s.recordFile);
    }
    else
        modlog::wrong("HUD: %s could not be written", s.recordFile.c_str());
    s.record.reset();
}

bool beginReplay(const std::string& name, std::string& answer, std::string& complaint)
{
    s.replay.reset();
    releaseValue(std::string());
    if (name.empty())
        return true;
    std::string text;
    if (std::FILE* const file = std::fopen(recordPath(name).c_str(), "rb"))
    {
        char some[4096];
        for (size_t read = std::fread(some, 1, sizeof(some), file); read; read = std::fread(some, 1, sizeof(some), file))
            text.append(some, read);
        std::fclose(file);
    }
    else
        return complaint = "there is no " + recordPath(name), false;
    std::unique_ptr<Record> record(new Record);
    if (!record->read(text, complaint))
        return false;
    s.replay = std::move(record);
    s.replayBegun = s.clock.now;
    s.replayAt = -1;
    answer = formatted(s.replay->seconds(), 'f', 0, 1, false, false) + " s of " + std::to_string(s.replay->tracks.size()) + " variables, again and again until hudBuilder.replay \"\"\n";
    return true;
}

void playRecord()
{
    if (!s.replay)
        return;
    if (s.clock.now - s.replayBegun > s.replay->seconds() + 0.5)
    {
        s.replayBegun = s.clock.now;
        s.replayAt = -1;
    }
    const int                before = s.replayAt;
    std::vector<std::string> now, events;
    static std::vector<std::string> s_values;
    if (before < 0)
        s_values.clear();
    s.replay->play(s.clock.now - s.replayBegun, s.replayAt, s_values, events);
    for (int at = before + 1; at <= s.replayAt; ++at)
        for (const Record::Change& change : s.replay->moments[static_cast<size_t>(at)].changes)
            holdValue(s.replay->tracks[static_cast<size_t>(change.track)].name, change.value);
    for (const std::string& event : events)
        s.events.raise(event, s.clock.now);
}

// Of "variables and calculations", in the order of update().
const char* const kStages[] = { "values of the game", "variables of the mod", "rules and warnings", "blows" };

bool costOf(std::string& answer)
{
    if (!s.costs)
    {
        s.costs = true;
        s.pictures = 0;
        s.painted = s.worked = 0.0;
        std::fill(std::begin(s.stages), std::end(s.stages), 0.0);
        for (const auto& one : s.parts.all())
            one->cost = 0.0;
        answer = "It is counted from now on: ask again in some seconds.\n";
        return true;
    }
    const double each = s.pictures ? 1000.0 / s.pictures : 0.0;
    answer = "The whole HUD: " + formatted(s.painted * each, 'f', 0, 3, false, false) + " ms a picture, over " + std::to_string(s.pictures) + "; variables and calculations: " +
             formatted(s.worked * each, 'f', 0, 3, false, false) + " ms\n";
    for (int i = 0; i < 4; ++i)
        answer += "  " + formatted(s.stages[i] * each, 'f', 7, 3, false, false) + " ms  (" + kStages[i] + ")\n";
    std::vector<const Part*> dear;
    for (const auto& one : s.parts.all())
        dear.push_back(one.get());
    std::sort(dear.begin(), dear.end(), [](const Part* a, const Part* b) { return a->cost > b->cost; });
    for (size_t i = 0; i < dear.size() && i < 12 && dear[i]->cost > 0.0; ++i)
        answer += "  " + formatted(dear[i]->cost * each, 'f', 7, 3, false, false) + " ms  " + dear[i]->name + "\n";
    modlog::note("HUD: " + answer);
    s.costs = false;
    return true;
}

// The frames of all parts that are seen, over everything else.
class Outline : public Shape
{
public:
    Outline() : Shape("HudExtendedOutlineShape") {}
    std::vector<std::pair<meme::Node*, meme::Rect>> places;

protected:
    void draw(const meme::Rect&) override
    {
        const meme::FontHandle font = m_system->loadFont("fonts/RobotoCondensed-Regular.ttf:7");
        for (const auto& one : places)
        {
            const meme::Rect& at = one.second;
            const Colour*     colour = colourAt(s.parts.find(one.first) ? 6 : 5);        // yellow what a line of ours is about, blue the rest
            LineLook          look;
            look.thickness = look.pixel = pixelSize();
            look.wide = unitShape(m_system);
            look.closed = true;
            const double right = at.x + at.width, foot = at.y + at.height;
            line({ { at.x, at.y }, { right, at.y }, { right, foot }, { at.x, foot }, { at.x, at.y } }, look, brush(*colour));
            float x = at.x + 1.0f;
            for (const char* letter = one.first->getName(); font && letter && *letter && at.width > 6.0f && at.height > 4.0f; ++letter)
            {
                meme::GlyphMetrics size;
                if (!m_system->getGlyphMetrics(*letter, font, &size))
                    continue;
                meme::Rect place = { x + size.leftBearing, at.y + size.verticalOffset, size.width, size.height, m_depth };
                meme::Quad quad(&place, nullptr);
                for (meme::QuadCorner& corner : quad.corners)
                    corner.color = meme::Color{ colour->red, colour->green, colour->blue, 1.0f };
                m_system->drawCharacter(*letter, font, &quad);
                x += size.leftBearing + size.width + size.rightBearing;
            }
        }
        places.clear();
    }
};
Outline* s_outline = nullptr;                                               // the tree owns it

bool outline(bool on, std::string& complaint)
{
    if (on && !s_outline)
    {
        Outline* const shape = new Outline;
        if (!s.builder->createShapeNode("IngameHud", "HudExtendedOutline", shape, 0.0f, 0.0f, 800.0f, 600.0f))
            return complaint = "there is no \"IngameHud\" to draw it in", false;
        shape->part = s.parts.of(s.system, "HudExtendedOutline");
        s_outline = shape;
        s.unsettled = true;
    }
    s.outlines = on;
    if (s_outline)
        s_outline->places.clear();
    return true;
}

Overlay* s_overlay = nullptr;                                               // the tree owns it

bool veilNamed(const std::string& name, Veil& out)
{
    static const char* const names[] = { "curve", "glow", "fringe", "shadow", "sway", "blur", "grey", "heat", "dark", "drops", "dust", "tint" };
    for (int i = 0; i < static_cast<int>(Veil::Count); ++i)
        if (lowered(name) == names[i])
            return out = static_cast<Veil>(i), true;
    return false;
}

float veil(Veil which)
{
    const std::unique_ptr<Expression>& one = s.veils[static_cast<int>(which)];
    return one ? static_cast<float>(std::max(0.0, one->value(s.clock))) : 0.0f;
}

const geom::HudImage* image()
{
    IBase* const drawer = classManager->getSingleton(std::string("QuadDrawer"));
    return drawer ? static_cast<const geom::HudImage*>(drawer->queryInterface(geom::kImageQuery)) : nullptr;
}

// The names and flags that the game draws into the world itself, as setNametagShowIf wants them.
void tellSigns()
{
    unsigned hidden = 0;
    for (int i = 0; i < 4; ++i)
        hidden |= s.signs[i] && !s.signs[i]->isTrue(s.clock) ? 1u << i : 0u;
    if (hidden == s.signsHidden)
        return;
    if (const geom::HudImage* const own = image())
        own->hide(hidden);
    s.signsHidden = hidden;
}

bool relief()                                                   // the player can have his HUD flat
{
    static const int s_setting = graphics::settingNamed("hud.relief");
    return s_setting < 0 || graphics::value(s_setting) != "0";
}

// Where a point of the HUD's own picture is on the screen, when that is bent (openbf2_hud.fx, LookPixel, the other way round).
void bentTo(float curve, float& x, float& y)
{
    const float wantX = (x - 0.5f) * 2.0f, wantY = (y - 0.5f) * 2.0f;
    float       atX = wantX, atY = wantY;
    for (int i = 0; i < 4 && curve > 0.0f; ++i)
    {
        const float by = 1.0f + 0.045f * curve * (atX * atX + atY * atY);
        atX = wantX / by;
        atY = wantY / by;
    }
    x = atX * 0.5f + 0.5f;
    y = atY * 0.5f + 0.5f;
}

geom::HudLook lookNow()
{
    geom::HudLook look;
    look.curve = relief() ? std::min(1.5f, veil(Veil::Curve)) : 0.0f;
    look.fringe = relief() ? std::min(2.0f, veil(Veil::Fringe)) : 0.0f;
    look.glow = std::min(2.0f, veil(Veil::Glow));
    look.shadow = std::min(1.0f, veil(Veil::Shadow));
    look.time = static_cast<float>(s.clock.now);
    return look;
}

// Before the HUD is drawn: the world as he sees it now, and the sheets of glass.
void beginWorld()
{
    s.plain = false;
    bool plates = false;
    for (const std::unique_ptr<Part>& one : s.parts.all())
        plates = plates || one->glass > 0.0;
    if (!s.veiled && !plates && !s.blows.any())
        return;
    const geom::HudImage* const own = image();
    if (!own)
    {
        s.plain = plates;
        return;
    }
    const double now = s.clock.now;
    geom::HudScene scene;
    scene.blur = std::min(1.0f, veil(Veil::Blur) + static_cast<float>(s.blows.level(Blow::Blur, now)));
    scene.grey = std::min(1.0f, veil(Veil::Grey) + static_cast<float>(s.blows.level(Blow::Grey, now)));
    scene.heat = std::min(1.0f, veil(Veil::Heat) + static_cast<float>(s.blows.level(Blow::Heat, now)));
    scene.dark = std::min(1.0f, veil(Veil::Dark));
    scene.drops = std::min(1.0f, veil(Veil::Drops));
    scene.dust = std::min(1.0f, veil(Veil::Dust));
    if (const Colour* const tint = veil(Veil::Tint) > 0.0f ? colourAt(s.tint) : nullptr)
    {
        const float of[4] = { tint->red, tint->green, tint->blue, std::min(1.0f, veil(Veil::Tint)) };
        std::copy(of, of + 4, scene.tint);
    }
    scene.time = static_cast<float>(now);
    if (scene.any())
        own->scene(scene);
    if (plates)
    {
        const float                 curve = lookNow().curve;
        std::vector<geom::HudPlate> all;
        const Edges                 edge = wholeScreen();
        for (const std::unique_ptr<Part>& one : s.parts.all())
        {
            if (one->glass <= 0.0 || (one->painted != s.clock.frame && one->painted + 1 != s.clock.frame) || one->hidden(s.system) || all.size() >= 24)
                continue;
            meme::Rect   at = one->area();
            const double fade = one->cull() ? one->cull()->fade() : 1.0, reveal = std::max(0.0, std::min(1.0, one->pose().reveal));
            if (one->feeler && one->feeler != one.get())     // it goes with that
            {
                one->feeler->solve();
                at.x += static_cast<float>(one->feeler->pose().offsetX);
                at.y += static_cast<float>(one->feeler->pose().offsetY);
            }
            geom::HudPlate   plate;
            plate.left = (at.x - edge.left) / (edge.right - edge.left);
            plate.top = (at.y - edge.top) / (edge.bottom - edge.top);
            plate.right = plate.left + at.width / (edge.right - edge.left);
            plate.foot = plate.top + at.height / (edge.bottom - edge.top);
            if (one->feeler)
            {
                bentTo(curve, plate.left, plate.top);
                bentTo(curve, plate.right, plate.foot);
            }
            plate.strong = static_cast<float>(std::min(1.0, one->glass) * std::max(0.0, std::min(1.0, one->pose().alpha)) * fade * reveal);
            plate.dark = static_cast<float>(one->glassDark);
            plate.radius = static_cast<float>(one->glassRadius / 600.0);
            plate.border = static_cast<float>(one->glassBorder);
            all.push_back(plate);
        }
        if (!all.empty())
            s.plain = !own->plates(all.data(), static_cast<int>(all.size()));
    }
}

// Which of our parts are in one that feels, at any depth. One that feels within another goes along with that already.
void findFeelers()
{
    for (const std::unique_ptr<Part>& one : s.parts.all())
        one->feeler = nullptr;
    bool any = false;
    for (const std::unique_ptr<Part>& one : s.parts.all())
    {
        if (!one->feels || one->feeler)
            continue;
        any = true;
        one->feeler = one.get();
        std::set<const meme::Node*> seen;
        std::vector<meme::Node*>    next(1, one->node->getChild(1));
        while (!next.empty())
        {
            meme::Node* const node = next.back();
            next.pop_back();
            if (!node || node == one->node || !seen.insert(node).second)
                continue;
            if (Part* const part = s.parts.find(node))
                part->feeler = one.get();
            for (int i = 0; i < node->getChildCount(); ++i)
                next.push_back(node->getChild(i));
        }
    }
    if (!any && s.moves && !s.quiet)
        modlog::wrong("HUD: setHudLook, setHudEffect or setHitEffect would move the HUD, but no part of it has hudBuilder.setNodeFeel 1: it stands still");
    s.quiet = s.quiet || s.moves;
}

// The parts right within one, that are in no other one there. The nodes of a HUD are no tree: one can hang in several places, and what comes after it can lead back to it.
void collectCorners(meme::Node* root)
{
    std::set<const meme::Node*> seen;
    std::vector<meme::Node*>    next(1, root);
    while (!next.empty())
    {
        meme::Node* const node = next.back();
        next.pop_back();
        if (!node || !seen.insert(node).second)
            continue;
        const bool placed = node != root && as<meme::TransformNode>(node);
        if (placed)
            s.corners.insert(node);
        for (int i = 0; i < node->getChildCount(); ++i)
            if (!(placed && i) && !(node == root && !i))        // 0 is the next one beside it, the others are within
                next.push_back(node->getChild(i));
    }
}

// The menu of the game has several places that a HUD hangs in: a mod of 2005 has its health and its ammunition at the corners, its messages beside, and the rest in IngameHud.
const char* const kRoots[] = { "IngameHud", "VehicleHuds", "Chat", "BottomLeftAnimateHud", "BottomLeftStaticHud", "BottomRightAnimateHud", "BottomRightStaticHud", "TopLayerHud" };

// Over all that the files have made, once they are read.
void beginBlows()
{
    // All names of a menu are one long list, of thousands with a HUD: looked through once, and again after more lines of the mod.
    if (s.rootsAt != s.said && (seenByPlayer() != 1.0 || larger() != 1.0 || forEyes()))
    {
        bool found = false;
        for (const char* const root : kRoots)
        {
            Part* const all = s.parts.of(s.system, root);
            found = found || all;
            if (all && !all->whole)
            {
                all->whole = s.unsettled = true;
                ++s.said;                                    // his own wish, without a line of the mod
            }
        }
        if (found)
            s.rootsAt = s.said;
    }
    if (larger() != 1.0 && !s.cornered)
    {
        s.cornered = true;
        s.corners.clear();
        s.opened.clear();
        s.single.clear();
        for (const char* const name : kRoots)
            if (meme::Node* const root = as<meme::Node>(s.system->findNamedObject(name)))
                collectCorners(root);
    }
    if (!s.blows.any() || s_overlay)
        return;
    Part* const all = s.parts.of(s.system, "IngameHud");
    Overlay* const shape = all ? new Overlay : nullptr;
    if (!shape || !s.builder->createShapeNode("IngameHud", "HudExtendedOverlay", shape, 0.0f, 0.0f, 800.0f, 600.0f))
        return;
    shape->part = s.parts.of(s.system, "HudExtendedOverlay");
    s_overlay = shape;
    s.unsettled = true;
}

unsigned countOf(const char* event)
{
    const Event* const one = s.events.find(event);
    return one ? one->count : 0;
}

void noteBlows()
{
    if (!s.blows.any())
        return;
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    if (!self)
        return;
    const double now = s.clock.now;
    for (const State::Blowing& one : s.blowing)
        s.blows.set(one.hit, one.blow, std::max(0.0, std::min(3.0, one.strength->value(s.clock))), one.seconds);
    const auto   number = [&](const char* name) { const float* const there = s.layer->getFloatByName(name); return there ? *there : 0.0f; };
    const auto   news = [&](const char* event, unsigned& seen) { const unsigned count = countOf(event); const bool is = count != seen; seen = count; return is; };
    if (news("Spawned", s.spawned))
        s.blows.calm();
    const float climb = number("PlayerClimb"), shaken = self->getCameraShake();
    if (climb < -6.5f)
    {
        s.falls = climb;
        s.fell = now;
    }
    const bool blast = shaken > 0.0f && shaken != s.shaken;
    s.shaken = shaken;
    const bool*  shows = s.layer->getBoolByName("HitDirectionShow");
    const bool   sided = shows && *shows;
    // The game knows which way the shot went: from there it did not come.
    const double side = self->getHitFromDirection() * 57.29577951308232 + 180.0 - viewYaw(), yaw = viewYaw();
    const bool   hurt = news("Hurt", s.hurt), vehicle = news("VehicleHurt", s.vehicleHurt);
    for (const combat::Hurt& one : combat::takeHurts())
    {
        s.told = now;
        s.blows.note(one.flags & combat::Machine ? Hit::Vehicle : one.flags & combat::Blast ? Hit::Explosion : one.flags & combat::Head ? Hit::Head : Hit::Bullet, one.share, sided, side, now, yaw);
    }
    const double lost = number("PlayerLost");
    if (hurt && s.fell >= 0.0 && now - s.fell < 0.4)
        s.blows.note(Hit::Fall, std::max(lost, std::min(1.0, (-s.falls - 6.5) / 15.0)), false, 0.0, now, yaw);
    else if (combat::told().hurts)
        return;                                              // the server says it itself
    else if (hurt)
        s.blows.note(blast ? Hit::Explosion : Hit::Bullet, lost, sided, side, now, yaw);
    else if (vehicle)
        s.blows.note(Hit::Vehicle, 0.2, sided, side, now, yaw);
}

void lookForWarnings()
{
    if (s.warnings.empty())
        return;
    for (size_t i = 0; i < s.warnings.size(); ++i)
        s.alerts.is(static_cast<int>(i), s.warnings[i].when->isTrue(s.clock), s.clock.now);
    const int which = s.alerts.choose(s.clock.now);
    if (which < 0)
        return showAlert(false, std::string(), 0, 0, 0);
    const Warning& one = s.warnings[static_cast<size_t>(which)];
    showAlert(true, one.words->words(s.clock), one.gravity, one.colour, s.alerts.count());
    const bool another = s.alertTurns != s.alerts.turns();
    if (another)
        s.events.raise("AlertBegan", s.clock.now);
    if (!one.sound.empty() && (another || (one.every > 0.0 && s.clock.now - s.alertSaid >= one.every)))
    {
        s.alertSaid = s.clock.now;
        playFor(nullptr, one.sound);
    }
    s.alertTurns = s.alerts.turns();
}

bool addAlert(const std::vector<std::string>& words, std::string& complaint)
{
    Warning one;
    one.name = words[0];
    one.when = calculation(words[1], complaint);
    one.words = one.when ? wordsOfMod(words[3], complaint) : nullptr;
    if (!one.words)
        return false;
    one.gravity = static_cast<int>(real(words, 2));
    const std::string colour = words.size() > 4 && !words[4].empty() ? words[4] : "White";
    Colour            any;
    if (!colourOf(colour, any, complaint))
        return false;
    one.colour = s.colourNames[lowered(colour)];
    one.sound = words.size() > 5 ? words[5] : std::string();
    one.every = real(words, 6);
    for (size_t i = 0; i < s.warnings.size(); ++i)
        if (lowered(s.warnings[i].name) == lowered(one.name))
        {
            s.alerts.grade(static_cast<int>(i), one.gravity);
            s.warnings[i] = std::move(one);
            return true;
        }
    s.alerts.add(one.gravity);
    s.warnings.push_back(std::move(one));
    return true;
}

bool say(const Command& command, const std::vector<std::string>& words, std::string& answer, std::string& complaint)
{
    if (!s.builder || !s.system || !s.layer)
        return complaint = "there is no HUD yet", false;
    ++s.said;
    if (!command.of.empty())
    {
        if (s.lost)
            return true;                                     // it has been told already why there is no such part
        const std::string name = s.builder->active();
        Part* const part = s.parts.of(s.system, name);
        if (!part)
            return complaint = "no part of the HUD is chosen: a create or setActiveObject comes first", false;
        s.unsettled = true;
        if (command.of == "ring" || command.of == "line" || command.of == "graph" || command.of == "sprite" || command.of == "frame" || command.of == "tape" || command.of == "panel")
            return shaped(*part, command.name, words, complaint);
        return about(*part, command.name, words, complaint);
    }
    const std::string& name = command.name;
    if (name == "createVariable")
    {
        const std::string type = lowered(words[1]);
        if (!makeValue(words[0], type == "bool" ? 'b' : type == "int" ? 'i' : type == "string" ? 's' : 'f', words.size() > 2 ? words[2] : std::string()))
            return complaint = "there is a variable \"" + words[0] + "\" already", false;
        return true;
    }
    if (name == "setVariableFrom")
    {
        Value value;
        if (!valueNamed(words[0], value))
            return complaint = "there is no variable \"" + words[0] + "\": hudBuilder.createVariable makes one", false;
        std::unique_ptr<Template>   text = value.type == 's' ? wordsOfMod(words[1], complaint) : nullptr;
        std::unique_ptr<Expression> from = value.type == 's' ? nullptr : calculation(words[1], complaint);
        if (!text && !from)
            return false;
        if (!feedValue(value.name, std::move(from), std::move(text)))
            return complaint = "\"" + words[0] + "\" is the game's: only a variable of hudBuilder.createVariable can be worked out", false;
        return true;
    }
    if (name == "createColor")
    {
        Colour colour;
        colour.red = static_cast<float>(real(words, 1));
        colour.green = static_cast<float>(real(words, 2));
        colour.blue = static_cast<float>(real(words, 3));
        colour.alpha = static_cast<float>(real(words, 4, 1.0));
        nameColour(words[0], colour);
        return true;
    }
    if (name == "addPalette")
    {
        Palette one;
        one.name = words[0];
        if (words.size() > 1 && !(one.when = calculation(words[1], complaint)))
            return false;
        one.fade = std::max(0.0, real(words, 2, 0.3));
        s.palettes.erase(std::remove_if(s.palettes.begin(), s.palettes.end(), [&](const Palette& old) { return lowered(old.name) == lowered(one.name); }), s.palettes.end());
        s.palettes.push_back(std::move(one));
        return true;
    }
    if (name == "setColor")
    {
        const int which = colourIndex(words[0], complaint);
        if (which < 0)
            return false;
        if (s.palettes.empty())
            return complaint = "hudBuilder.addPalette comes first", false;
        Colour tone;
        tone.red = static_cast<float>(real(words, 1));
        tone.green = static_cast<float>(real(words, 2));
        tone.blue = static_cast<float>(real(words, 3));
        tone.alpha = static_cast<float>(real(words, 4, 1.0));
        s.palettes.back().tones[which] = tone;
        return true;
    }
    if (name == "setMapNodePlace")
    {
        std::unique_ptr<Expression> when = calculation(words.size() > 1 ? words[1] : std::string("1"), complaint);
        if (!when)
            return false;
        if (!s.builder->mapForHud())
            return complaint = "this HUD has no small map: hudBuilder.createMapNode", false;
        s.mapPart = words[0];
        s.mapOf = nullptr;
        s.mapWhen = std::move(when);
        return true;
    }
    if (name == "setNametagShowIf")
    {
        const char* const kinds[] = { "players", "orders", "flags", "things" };
        const std::string kind = lowered(words[0]);
        for (int i = 0; i < 4; ++i)
            if (kind == kinds[i])
                return (s.signs[i] = calculation(words[1], complaint)) != nullptr;
        return complaint = "\"" + words[0] + "\" is none of players, orders, flags, things", false;
    }
    if (name == "setKillTexts")
    {
        std::unique_ptr<Expression> when = calculation(words[0], complaint);
        if (!when)
            return false;
        s.killTexts = std::move(when);
        return true;
    }
    if (name == "setHudPages")
    {
        s.pages = std::max(0, std::min(20, static_cast<int>(real(words, 0))));
        showPage(s.page = 1);
        return true;
    }
    if (name == "createEvent")
    {
        std::unique_ptr<Expression> when;
        if (words.size() > 1 && !(when = calculation(words[1], complaint)))
            return false;
        Event& event = s.events.make(words[0]);
        if (!event.ofMod)
            return complaint = "\"" + event.name + "\" is an event of the game", false;
        s.rules.erase(std::remove_if(s.rules.begin(), s.rules.end(), [&](const Rule& rule) { return rule.event == &event; }), s.rules.end());
        if (when)
        {
            Rule rule;
            rule.event = &event;
            rule.when = std::move(when);
            s.rules.push_back(std::move(rule));
        }
        return true;
    }
    if (name == "raiseEvent")
        return s.events.raise(words[0], s.clock.now) || (complaint = noEvent(words[0]), false);
    if (name == "createAnimation")
    {
        Animation* animation = animationNamed(words[0]);
        if (!animation)
        {
            s.animations.emplace_back(new Animation);
            animation = s.animations.back().get();
        }
        *animation = Animation();
        animation->name = words[0];
        animation->seconds = std::max(0.01, real(words, 1));
        const std::string repeat = words.size() > 2 ? lowered(words[2]) : "once";
        animation->repeat = repeat == "loop" ? Repeat::Loop : repeat == "swing" ? Repeat::Swing : Repeat::Once;
        s.animation = animation;
        return true;
    }
    if (name == "addAnimationKey" || name == "addAnimationSound" || name == "addAnimationPoint")
    {
        if (!s.animation)
            return complaint = "hudBuilder.createAnimation comes first", false;
        if (name == "addAnimationSound")
        {
            SoundKey sound;
            sound.time = std::max(0.0, real(words, 0));
            sound.sound = words[1];
            s.animation->add(sound);
            return true;
        }
        if (name == "addAnimationPoint")
        {
            Stop stop;
            stop.time = std::max(0.0, real(words, 0));
            stop.x = real(words, 1);
            stop.y = real(words, 2);
            s.animation->turns = s.animation->turns || (words.size() > 3 && words[3] == "1");
            s.animation->add(stop);
            return true;
        }
        Key key;
        propertyNamed(words[0], key.property);
        if (!inAnimations(key.property))
            return complaint = "an animation moves OffsetX, OffsetY, Scale, ScaleX, ScaleY, Rotation, Alpha, Red, Green, Blue, Reveal, Shine or Draw, not " + std::string(propertyName(key.property)), false;
        key.time = std::max(0.0, real(words, 1));
        key.value = real(words, 2);
        if (words.size() > 3)
            curveNamed(words[3], key.curve);
        if (key.time > s.animation->seconds + 1.0e-6)
            return complaint = "\"" + s.animation->name + "\" lasts " + formatted(s.animation->seconds, 'f', 0, 2, false, false) + " s: a key at " + words[1] + " would never come", false;
        s.animation->add(key);
        return true;
    }
    if (name == "createRingNode" || name == "createLineNode" || name == "createGraphNode" || name == "createSpriteNode" || name == "createFrameNode" || name == "createTapeNode" || name == "createPanelNode" || name == "createCameraNode")
        return drawn(name, words, complaint);
    if (name == "createLayerNode")
    {
        s.lost = false;
        return s.builder->createSplitNode(words[0], words[1]) || s.lost || (complaint = "\"" + words[1] + "\" could not be made in \"" + words[0] + "\"", false);
    }
    if (name == "addAlert")
        return addAlert(words, complaint);
    if (name == "setHudLook")
    {
        const bool glass = lowered(words[0]) == "glass";
        const struct { Veil veil; const char* value; } all[] = { { Veil::Curve, "0.6" }, { Veil::Glow, "0.6" }, { Veil::Fringe, "0.55" }, { Veil::Shadow, "0.6" }, { Veil::Sway, "5" } };
        for (const auto& one : all)
            s.veils[static_cast<int>(one.veil)] = glass ? calculation(one.value, complaint) : nullptr;
        s.veiled = std::any_of(std::begin(s.veils), std::end(s.veils), [](const std::unique_ptr<Expression>& one) { return one != nullptr; });
        s.moves = s.moves || glass;
        return true;
    }
    if (name == "setHudEffect")
    {
        Veil which = Veil::Curve;
        veilNamed(words[0], which);
        std::unique_ptr<Expression> value = calculation(words[1], complaint);
        Colour                      any;
        if (!value || (words.size() > 2 && !colourOf(words[2], any, complaint)))
            return false;
        if (words.size() > 2)
            s.tint = s.colourNames[lowered(words[2])];
        s.veils[static_cast<int>(which)] = std::move(value);
        s.moves = s.moves || which <= Veil::Sway;
        return s.veiled = true;
    }
    if (name == "setHitEffect")
    {
        Hit  hit = Hit::Any;
        Blow blow = Blow::Shake;
        hitNamed(words[0], hit);
        blowNamed(words[1], blow);
        std::unique_ptr<Expression> strength = calculation(words.size() > 2 ? words[2] : "1", complaint);
        if (!strength)
            return false;
        s.blows.set(hit, blow, 1.0, std::max(0.0, real(words, 3)));
        s.blowing.erase(std::remove_if(s.blowing.begin(), s.blowing.end(), [&](const State::Blowing& one) { return one.hit == hit && one.blow == blow; }), s.blowing.end());
        s.blowing.push_back(State::Blowing{ hit, blow, std::move(strength), std::max(0.0, real(words, 3)) });
        s.moves = s.moves || blow <= Blow::Dark;
        return true;
    }
    if (name == "setHitPicture")
        return s.crack = pictureNamed(words[0]), true;
    if (name == "setGameTexture")
        return gamePicture(words[0], words[1], complaint);
    if (name == "beginModel")
        return beginModel(words, complaint);
    if (name == "endModel")
        return complaint = "there is no model to end", false;
    if (name == "createModelNode")
    {
        Values own;
        if (!valuesOf(words, 3, own, complaint))
            return false;
        const Model* const model = modelNamed(words[2], complaint);
        return model && placeModel(words[0], words[1], *model, own, complaint);
    }
    if (name == "addModelValues")
    {
        Values own;
        if (!valuesOf(words, 1, own, complaint))
            return false;
        s.sheets.add(words[0], own);
        return true;
    }
    if (name == "createRepeatNode")
        return repeatModel(words, complaint);
    if (name == "variables")
    {
        const std::string part = words.empty() ? std::string() : lowered(words[0]);
        for (const Value& one : values())
            if (part.empty() || lowered(one.name).find(part) != std::string::npos)
                answer += one.name + " = " + shown(one) + (one.about.empty() ? "" : "   " + one.about) + "\n";
        return true;
    }
    if (name == "events")
    {
        for (const auto& one : s.events.all())
            answer += one->name + (one->last < 0.0 ? "" : ", " + formatted(s.clock.now - one->last, 'f', 0, 1, false, false) + " s ago, " + std::to_string(one->count) + " times") +
                      (one->about.empty() ? "" : "   " + one->about) + "\n";
        return true;
    }
    if (name == "hold")
    {
        Value value;
        if (!valueNamed(words[0], value))
            return complaint = "there is no variable \"" + words[0] + "\"", false;
        if (words.size() > 1)
            holdValue(value.name, words[1]);
        else
            releaseValue(value.name);
        return true;
    }
    if (name == "record")
        return beginRecord(std::max(0.1, std::min(600.0, real(words, 0, 10.0))), words.size() > 1 ? words[1] : std::string(), answer);
    if (name == "replay")
        return beginReplay(words[0], answer, complaint);
    if (name == "cost")
        return costOf(answer);
    if (name == "outline")
        return outline(words[0] == "1" || lowered(words[0]) == "true", complaint);
    complaint = "hudBuilder." + name + " is not there yet";
    return false;
}

std::string run(const std::string& name, const std::vector<std::string>& words)
{
    if (name == "help")
        return help(words.empty() ? std::string() : words[0]);
    const Command* const one = command(name);
    std::string          answer, complaint;
    if (!one || (fits(*one, words, complaint) && say(*one, words, answer, complaint)))
        return answer;
    if (one && name.compare(0, 6, "create") == 0 && !one->arguments.empty() && one->arguments[0].wants == Wants::Part)
        s.lost = true;                                       // what follows is about a part that is not there
    if (io::mainConsole && !modlog::where().empty())
        modlog::wrong("HUD: %s: hudBuilder.%s: %s", where().c_str(), name.c_str(), complaint.c_str());
    return complaint;
}

// One object for each command, as pageBuilder has them: the number of words differs, and what is wrong with them the book tells.
class Said : public ConsoleObjectBaseImpl
{
public:
    explicit Said(const std::string& name) : m_name(name)
    {
        m_objectName = "hudBuilder";
        m_functionName = m_name.c_str();
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 10;
        m_returnType = "std::string";
        m_hasReturnValue = true;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return hudManager != nullptr; }
    void executeObjectMethod() override
    {
        std::vector<std::string> words;
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        m_told = run(m_name, words);
    }
    std::string getReturnValueAsString() const override { return m_told; }
    BF2_CC_COMMON_HOOKS

private:
    std::string m_name, m_told;
};

// Which corner of the screen a part stands in that is in no other one: from there it grows. What stands around the middle does not. Of a group that reaches over most of the
// screen, as HUDs of 2005 have them, or that has no size of its own, each part stands for itself: all of them grow from the same corner, so they keep together.
// What stands on something of the world stays there and grows around its middle.
void lookWhereItStands(meme::Node* node, const meme::Rect& bounds, bool onThing)
{
    if (!s.corners.count(node))
        return;
    if (onThing)
    {
        s.grows = true;
        s.growX = bounds.x + 0.5f * bounds.width;
        s.growY = bounds.y + 0.5f * bounds.height;
        return;
    }
    const Edges all = edges(nullptr);
    const float wide = all.right - all.left, high = all.bottom - all.top, x = bounds.x + 0.5f * bounds.width, y = bounds.y + 0.5f * bounds.height;
    bool        covers = bounds.width >= 0.55f * wide || bounds.height >= 0.6f * high || bounds.width < 2.0f || bounds.height < 2.0f;
    if (covers && s.opened.insert(node).second)
    {
        const std::size_t had = s.corners.size();
        collectCorners(node);
        if (s.corners.size() == had)
            s.single.insert(node);
    }
    covers = covers && !s.single.count(node);
    const bool tall = bounds.height >= 0.6f * high;                 // a list of messages: it begins at its top
    s.grows = !covers && (std::fabs(x) > 0.2f * wide || std::fabs(y) > 0.27f * high || (tall && bounds.width < 0.55f * wide && bounds.x - all.left < 0.15f * wide));
    s.growX = x < -0.17f * wide ? all.left : x > 0.17f * wide ? all.right : 0.0f;
    s.growY = tall || y < -0.17f * high ? all.top : y > 0.17f * high ? all.bottom : 0.0f;
}

void placed(meme::System* system, meme::Node* node, meme::Rect& bounds)
{
    if (s.before)
        s.before(system, node, bounds);
    if (system != s.system)
        return;
    Part* const part = s.parts.find(node);
    if (part && part->place)
        part->put(bounds);
    if (s.cornered)
        lookWhereItStands(node, bounds, part && !part->thing.empty());
    if (s.outlines && s_outline && node->getName())
    {
        for (auto& one : s_outline->places)
            if (one.first == node)
            {
                one.second = bounds;
                return;
            }
        if (s_outline->places.size() < 400)
            s_outline->places.emplace_back(node, bounds);
    }
}

void missing(const std::string& name, const char* kind, const char* so)
{
    Value             there;
    const std::string meant = s_names.meant(name);
    if (valueNamed(name, there))
        modlog::wrong("HUD: %s: \"%s\" is a variable, but not %s: %s", where().c_str(), name.c_str(), kind, so);
    else
        modlog::wrong("HUD: %s: there is no variable \"%s\"%s: %s", where().c_str(), name.c_str(), meant.empty() ? "" : ("; is it \"" + meant + "\"?").c_str(), so);
}

template<class T> T* stood(const std::string& name, const char* kind, T Stand::*of)
{
    std::unique_ptr<Stand>& stand = s.stands[name];
    if (!stand)
    {
        stand.reset(new Stand);
        missing(name, kind, "it stands at nothing");
    }
    return &(stand.get()->*of);
}

} // anonymous namespace

std::string noEvent(const std::string& name)
{
    std::vector<std::string> all;
    for (const auto& one : s.events.all())
        all.push_back(one->name);
    const std::string meant = nearest(name, all);
    return "there is no event \"" + name + "\"" + (meant.empty() ? ": hudBuilder.events lists them" : "; is it \"" + meant + "\"?");
}

static void forgetPlaces();

void begin(Bf2HudBuilder* builder, meme::System* system)
{
    silence();
    forgetPlaces();
    s.parts.clear();
    s.sounding.clear();
    s.rootsAt = ~0u;
    s.kept.clear();
    s.rules.clear();
    s.animations.clear();
    s.animation = nullptr;
    s.lost = s.unsettled = false;
    s.said = 0;
    s.models.clear();
    s.sheets.clear();
    s.instead.forget();
    s.blows.forget();
    s.palettes.clear();
    s.colours = s.tones;
    s.pages = 0;
    showPage(s.page = 1);
    s.corners.clear();
    s.opened.clear();
    s.single.clear();
    s.cornered = s.grows = false;
    s.crack = 0;
    for (std::unique_ptr<Expression>& one : s.veils)
        one.reset();
    s.veiled = s.moves = s.quiet = false;
    s.blowing.clear();
    s.warnings.clear();
    s.alerts.clear();
    s_overlay = nullptr;
    s.writing = nullptr;
    s.within.clear();
    s.deep = 0;
    s.builder = builder;
    s.system = system;
    s.layer = static_cast<HudInformationLayer*>(g_hudInformationLayer);
    s.yaw = s.pitch = nullptr;
    if (!s.layer)
        return;
    beginValues(*s.layer);
    static bool marked = true;
    Value there;
    if (!valueNamed("HudExtended", there))
        s.layer->registerBool("HudExtended", &marked);       // for "hudBuilder.hasVariable HudExtended": the game of EA has none
    if (s.colours.empty())
    {
        const struct { const char* name; float red, green, blue; } basic[] = { { "White", 1, 1, 1 }, { "Black", 0, 0, 0 }, { "Grey", 0.5f, 0.5f, 0.5f }, { "Red", 1, 0.3f, 0.3f },
            { "Green", 0.4f, 0.85f, 0.45f }, { "Blue", 0.35f, 0.7f, 1 }, { "Yellow", 1, 0.85f, 0.3f }, { "Orange", 1, 0.6f, 0.2f } };
        for (const auto& one : basic)
        {
            Colour colour;
            colour.red = one.red;
            colour.green = one.green;
            colour.blue = one.blue;
            nameColour(one.name, colour);
        }
    }
    if (!s.filtering)
    {
        s.filtering = true;
        s.before = meme::transformBoundsFilter;
        meme::transformBoundsFilter = &placed;
    }
}

// Before the system closes, which walks through its tree and frees all that it finds there: a stage is not its own.
void putAway(bool away);

// These calculations look at variables of the HUD that has them, and go with it.
static void forgetPlaces()
{
    for (std::unique_ptr<Expression>& one : s.signs)
        one.reset();
    tellSigns();
    s.mapWhen.reset();
    s.killTexts.reset();
    s.mapPart.clear();
    s.mapOf = nullptr;
    s.mapKnown = s.mapThere = false;
}

void end()
{
    putAway(false);
    silence();
    forgetPlaces();
    s.parts.unlink();
    s.parts.clear();
    s.sounding.clear();
    for (std::unique_ptr<meme::Data>& one : s.kept)          // a value belongs to the node that shows it, as those of 2005 do
        one.release();
    s.kept.clear();
    if (s.filtering)
        meme::transformBoundsFilter = s.before;
    s.filtering = false;
    s.builder = nullptr;
    s.system = nullptr;
    s.layer = nullptr;
    s.yaw = s.pitch = nullptr;
    s_outline = nullptr;
    s_overlay = nullptr;
    s.outlines = false;
    s.record.reset();
    s.replay.reset();
    endValues();
}

static void readChoices();

void update(float delta)
{
    if (!s.layer)
        return;
    if (s.said)                                              // of the picture before: who was seen in it
    {
        for (Part* const one : s.sounding)
            soundsOf(*one, one->sounds, one->painted == s.clock.frame);
        stepVoices();
    }
    s.clock.now += (std::max)(0.0f, delta);
    if (!++s.clock.frame)
        ++s.clock.frame;
    readChoices();
    if (!s.said && (seenByPlayer() != 1.0 || larger() != 1.0 || forEyes()))
        beginBlows();
    if (!s.said && !s.costs && !s.record && !s.replay)       // a HUD without a line of ours: nothing is worked out for it
        return;
    workPalettes(delta);
    const double begun = s.costs ? stopwatch() : 0.0;
    double       before = begun;
    const auto   stage = [&](int which) {
        if (!s.costs)
            return;
        const double now = stopwatch();
        s.stages[which] += now - before;
        before = now;
    };
    readScreen(s.system);
    readValues(delta, s.clock, s.events);
    playRecord();
    applyHeld();
    stage(0);
    workValues(s.clock);
    keepRecord();
    stage(1);
    for (Rule& rule : s.rules)
    {
        const bool is = rule.when->isTrue(s.clock);
        if (is && !rule.was)
        {
            rule.event->last = s.clock.now;
            ++rule.event->count;
        }
        rule.was = is;
    }
    lookForWarnings();
    stage(2);
    beginBlows();
    noteBlows();
    stage(3);
    if (s.unsettled)
    {
        s.unsettled = false;
        s.parts.settle(s.system);
        findFeelers();
    }
    if (s.costs)
    {
        s.worked += stopwatch() - begun;
        ++s.pictures;
    }
}

meme::TextureHandle pictureIfThere(const std::string& file)
{
    return s.system && !file.empty() && anyPictureThere(file) ? pictureNamed(file) : 0;
}

// The small map goes with its part, wherever that is moved; back where it was when it is no longer to be there.
void placeMap()
{
    meme::Bf2MenuMapNode* const map = s.mapWhen && s.builder ? s.builder->mapForHud() : nullptr;
    if (!map)
        return;
    // A part has its place only once it was drawn. While the map is open its part may be hidden: the map comes back to where that was.
    if (!s.mapOf)
        s.mapOf = s.parts.of(s.system, s.mapPart);
    const Part* const part = s.mapOf;
    if (part && part->painted + 1 >= s.clock.frame && part->painted <= s.clock.frame && part->painted)
    {
        s.mapArea = part->area();
        s.mapKnown = s.mapArea.width > 1.0f && s.mapArea.height > 1.0f;
    }
    const bool there = s.mapKnown && s.mapWhen->isTrue(s.clock);
    if (there)
    {
        if (!s.mapThere)
            map->smallForHud(s.mapPlace, s.mapSize);
        map->standForHud(Vec2{ s.mapArea.x, s.mapArea.y }, Vec2{ s.mapArea.width, s.mapArea.height }, square(s.system), false);
    }
    else if (s.mapThere)
        map->standForHud(s.mapPlace, s.mapSize, 0, true);
    s.mapThere = there;
}

bool killsAsText() { return !s.killTexts || s.killTexts->isTrue(s.clock); }

bool counting() { return s.costs; }

double stopwatch() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void painting(bool begins)
{
    if (s.system && s.layer && begins)
    {
        placeMap();
        tellSigns();
        beginWorld();
    }
    if (!begins && s.system)
        paintScreens(s.system);
    if (!s.costs)
        return;
    if (begins)
        s.paintBegun = stopwatch();
    else if (s.paintBegun > 0.0)
        s.painted += stopwatch() - s.paintBegun;
}

void forget()
{
    silence();
    s.blows.calm();
    s.alerts.calm();
    s.fell = s.told = -1.0;
    s.events.forget();
    s.parts.forget();
    for (Rule& rule : s.rules)
    {
        rule.when->forget();
        rule.was = false;
    }
    forgetValues();
}

void used(const void* variable) { s.said += isNewValue(variable); }

void unknown(const std::string& name, const char* kind) { missing(name, kind, "the condition stays as it was"); }

bool* boolOf(const std::string& name)
{
    bool* const there = s.layer ? s.layer->getBoolByName(name) : nullptr;
    used(there);
    return there ? there : stood(name, "true or false", &Stand::flag);
}
int* intOf(const std::string& name)
{
    int* const there = s.layer ? s.layer->getIntByName(name) : nullptr;
    used(there);
    return there ? there : stood(name, "a whole number", &Stand::whole);
}
float* floatOf(const std::string& name)
{
    float* const there = s.layer ? s.layer->getFloatByName(name) : nullptr;
    used(there);
    return there ? there : stood(name, "a number", &Stand::number);
}
const char** textOf(const std::string& name)
{
    const char** const there = s.layer ? s.layer->getStringByName(name) : nullptr;
    used(there);
    return there ? there : stood(name, "words", &Stand::text);
}
const wchar_t** wideTextOf(const std::string& name)
{
    const wchar_t** const there = s.layer ? s.layer->getWideStringByName(name) : nullptr;
    return there ? there : stood(name, "words", &Stand::wide);
}

void fault(int line, const std::string& what)
{
    if (s.lost)
        return;
    modlog::wrong("HUD: %s: %s (Bf2HudBuilder.cpp %d)", where().c_str(), what.c_str(), line);
}

void lost(bool now) { s.lost = now; }

const Clock&         clock() { return s.clock; }
Events&              events() { return s.events; }
Parts&               parts() { return s.parts; }
const Names&         names() { return s_names; }
HudInformationLayer* layer() { return s.layer; }
bool beginPicture()
{
    const geom::HudImage* const own = lookNow().any() ? image() : nullptr;
    return own && own->begin();
}

void endPicture()
{
    if (const geom::HudImage* const own = image())
        own->end(lookNow());
}

bool plainGlass(const Part& of) { return s.plain && &of != s.mapOf; }      // the map is painted before the part that it stands in: a sheet would lie on it
Bf2HudBuilder*       builder() { return s.builder; }

const Colour* colourNamed(const std::string& name)
{
    const auto there = s.colourNames.find(lowered(name));
    return there == s.colourNames.end() ? nullptr : &s.colours[static_cast<size_t>(there->second)];
}

Blows&              blows() { return s.blows; }
meme::TextureHandle crackPicture() { return s.crack; }

const Colour* colourAt(int index) { return index >= 0 && index < static_cast<int>(s.colours.size()) ? &s.colours[static_cast<size_t>(index)] : nullptr; }

std::string pictureInstead(const char* name) { return s.instead.any() && name ? s.instead.of(name, &pictureThere) : std::string(); }

void play(const std::string& sound)
{
    if (g_bfSound && !sound.empty())
        g_bfSound->playSound(sound);
}

double lagging() { return relief() ? veil(Veil::Sway) : 0.0; }

namespace {
// What the player has chosen: asked for with each quad, so it is looked up now and then only.
enum class Eyes { Any, Deutan, Tritan };
struct Choices
{
    double read = -1.0, opacity = 1.0, size = 1.0;
    Eyes   eyes = Eyes::Any;
} s_choices;
std::string chosen(const char* name)
{
    const int which = graphics::settingNamed(name);
    return which < 0 ? std::string() : graphics::value(which);
}
double partOf(const char* name, double least, double most)
{
    const double value = std::atof(chosen(name).c_str());
    return value > 0.0 ? std::max(least, std::min(most, value)) : 1.0;
}
}
static void readChoices()
{
    const double now = stopwatch();
    if (s_choices.read >= 0.0 && now - s_choices.read < 0.5)
        return;
    s_choices.read = now;
    s_choices.opacity = partOf("hud.opacity", 0.2, 1.0);
    s_choices.size = partOf("hud.size", 0.6, 1.8);
    const std::string eyes = chosen("hud.colours");
    s_choices.eyes = eyes == "deutan" ? Eyes::Deutan : eyes == "tritan" ? Eyes::Tritan : Eyes::Any;
}
double seenByPlayer() { return s_choices.opacity; }
double larger() { return s_choices.size; }
bool   forEyes() { return s_choices.eyes != Eyes::Any; }
void   forEyes(float& red, float& green, float& blue)
{
    const float r = red, g = green, b = blue, light = 0.3f * r + 0.59f * g + 0.11f * b;
    if (s_choices.eyes == Eyes::Tritan)
    {
        // Blue and yellow are what he does not tell apart: blue goes to a light green, yellow to red.
        const float blueness = b - std::max(r, g), yellow = std::min(r, g) - b;
        if (blueness > 0.0f)
            green = std::min(1.0f, g + 0.7f * blueness);
        else if (yellow > 0.0f)
            green = g - 0.45f * yellow;
        return;
    }
    // Red goes to orange, green to blue: he tells them by light and by blue.
    const float redness = r - std::max(g, b), greenness = g - std::max(r, b);
    if (redness > 0.0f)
        green = std::min(1.0f, g + 0.45f * redness);
    else if (greenness > 0.0f)
    {
        blue = std::min(1.0f, b + 0.85f * greenness);
        red = r * (1.0f - 0.6f * greenness);
        green = g - 0.18f * greenness;
    }
    (void)light;
}

void grown(meme::Quad& quad, meme::Rect& clip)
{
    const float by = static_cast<float>(larger());
    if (by == 1.0f || !s.grows || !s.cornered || (hudManager && hudManager->isPointerEnabled()))
        return;
    for (meme::QuadCorner& corner : quad.corners)
    {
        corner.x = s.growX + (corner.x - s.growX) * by;
        corner.y = s.growY + (corner.y - s.growY) * by;
    }
    if (quad.clip)
    {
        const meme::Rect was = *quad.clip;
        clip = was;
        clip.x = s.growX + (was.x - s.growX) * by;
        clip.y = s.growY + (was.y - s.growY) * by;
        clip.width = was.width * by;
        clip.height = was.height * by;
        quad.clip = &clip;
    }
}

// All of the HUD, and with it the names and flags that hang in the air: the renderer draws those.
void putAway(bool away)
{
    if (s.away == away)
        return;
    s.away = away;
    interfaceLight().putOut(InterfaceLight::Player, away, [](const std::string& line) {
        std::string answer, digits;
        if (!io::mainConsole)
            return digits;
        const int access = io::mainConsole->getAccess();
        io::mainConsole->setAccess(3);                          // renderer.* asks for more than what a player may type
        io::mainConsole->executeLine(line + "\n", answer, false, false, false, false, false);
        io::mainConsole->setAccess(access);
        for (const char letter : answer)
            if (letter >= '0' && letter <= '9')
                digits += letter;
        return digits;
    });
}

bool hides() { return s.away && !(hudManager && hudManager->isPointerEnabled()); }

bool pressed(const std::string& key)
{
    if (key.empty())
        return false;
    if (vision::pressed(key) || gunturn::pressed(key))
        return true;
    static const int s_hide = graphics::settingNamed("hud.key.hide"), s_page = graphics::settingNamed("hud.key.page");
    if (s_hide >= 0 && graphics::value(s_hide) == key)
        return putAway(!s.away), true;
    static const int s_mark = graphics::settingNamed("hud.key.mark");
    if (s_mark >= 0 && graphics::value(s_mark) == key && squads::lead().marks > 0)
    {
        // Twice within a moment: danger.
        static double s_last = -1.0;
        const double  now = stopwatch();
        float         x = 0.0f, y = 0.0f, z = 0.0f;
        if (viewedPlace(x, y, z))
            squads::ask(squads::wishToPoint(now - s_last < 0.45 ? 1 : 0, x, y, z));
        s_last = now;
        return true;
    }
    if (s_page >= 0 && graphics::value(s_page) == key && cameras::nextCamera())
        return true;
    if (s.pages > 1 && s_page >= 0 && graphics::value(s_page) == key)
    {
        s.page = s.page % s.pages + 1;
        showPage(s.page);
        s.events.raise("PageTurned", s.clock.now);
        return true;
    }
    return false;
}

void released(const std::string& key) { vision::released(key); }

double motion()
{
    static const int s_setting = graphics::settingNamed("hud.motion");
    static double    s_value = 1.0, s_read = -1.0;
    if (s_read < 0.0 || s.clock.now - s_read > 0.5 || s.clock.now < s_read)
    {
        s_read = s.clock.now;
        const std::string value = s_setting < 0 ? std::string() : graphics::value(s_setting);
        s_value = value == "none" ? 0.0 : value == "less" ? 0.35 : 1.0;
    }
    return s_value;
}

double viewYaw()
{
    if (!s.yaw && s.layer)
        s.yaw = s.layer->getFloatByName("PlayerAngle");
    return s.yaw ? *s.yaw * 57.29577951308232 : 0.0;
}

double viewPitch()
{
    if (!s.pitch && s.layer)
        s.pitch = s.layer->getFloatByName("PlayerElevation");
    return s.pitch ? *s.pitch * 57.29577951308232 : 0.0;
}

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList list;
    static std::vector<std::unique_ptr<Said>> made;
    if (made.empty())
        for (const Command& one : commands())
        {
            made.push_back(std::unique_ptr<Said>(new Said(one.name)));
            list.push_back(made.back().get());
        }
    return list;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif

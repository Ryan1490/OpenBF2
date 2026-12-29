// [CHOSEN, not recovered] See HudBook.h.
#include "HudBook.h"
#include "HudAnimation.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

struct Row
{
    const char* group;
    const char* name;
    const char* of;
    const char* wants;          // "name:kind", in [] what can be left out; one(a,b): one of these
    const char* about;
};

const Row kRows[] = {
    { "variables", "createVariable", "", "name:new type:one(bool,int,float,string) [value:words]", "a variable of the mod; hudItems.setBool and the like write into it" },
    { "variables", "setVariableFrom", "", "name:variable value:calculation", "worked out for each picture; of a string: words with variables in them" },
    { "variables", "createColor", "", "name:new red:number green:number blue:number [alpha:number]", "a colour with a name, from 0 to 1" },
    { "variables", "addPalette", "", "name:new [when:calculation] [fade:number]", "other tones for colours that have a name, for as long as this is true; of several the last one counts. The setColor lines behind it are its own" },
    { "variables", "setColor", "", "name:colour red:number green:number blue:number [alpha:number]", "this colour in the palette of the last addPalette" },
    { "variables", "createEvent", "", "name:new [when:calculation]", "an event of the mod; with a condition it comes whenever that becomes true" },
    { "variables", "addAlert", "", "name:new when:calculation gravity:whole words:words [colour:colour] [sound:sound] [every:number]", "a warning. Of all that are true the gravest is in AlertShow, AlertText, AlertColor and AlertGravity, one at a time; its sound comes with it, and again after so many seconds" },
    { "variables", "raiseEvent", "", "name:event", "the event comes now, from a button for example" },
    { "variables", "setNodeShowIf", "part", "when:calculation", "seen only while this is true, besides what it was seen for already" },
    { "variables", "setNodeLink", "part", "value:calculation [effects:rest]", "what it shows comes over a link that is so good, 0 to 100: worn below 60, torn below 25, gone at 0; glitch and snow, or the effects named" },
    { "variables", "setNodeValue", "part", "property:property value:calculation", "this property is worked out for each picture" },

    { "place", "setNodeAnchor", "part", "across:one(left,center,right,wide) down:one(top,middle,bottom,tall)", "its two numbers count from that edge of the screen, whatever its shape" },
    { "place", "setNodeAnchorTo", "part", "thing:words [edge:flag]", "it stands on that thing of the world: Mate1, Flag1, Contact1, Mark1, Order, Target, Missile, Ride, or in a direction: Nose, Way, Gun, Horizon; edge 1: at the edge of the screen when that is not on it" },
    { "place", "setNodeFit", "part", "how:one(round,fill,stretch,none) [shape:number]", "what is there for the whole screen, on every shape of it. round: what is round stays so, and its edge goes on to that of the screen; fill: larger until nothing is free; stretch: from edge to edge. Its width over its height, when its file is not so" },
    { "place", "setNodeScale", "part", "across:number [down:number]", "larger or smaller, with all that is in it" },
    { "place", "setNodeRotation", "part", "degrees:number", "turned about its pivot, clockwise" },
    { "place", "setNodePivot", "part", "across:number down:number", "what it turns and grows about: 0 0 is its left top, 0.5 0.5 its middle" },
    { "place", "setNodeLayout", "part", "flow:one(row,column,grid,ring,none) [gap:number] [columns:whole]", "what is in it stands beside or below each other by itself; what is not seen leaves no gap. ring: on a circle about its middle, the first one above, the others clockwise; the gap is then the radius" },

    { "place", "setMapNodePlace", "", "part:part [when:calculation]", "the small map stands in that part, as wide and as high as it and with straight edges, for as long as this is true; else where it was" },

    { "animation", "setNodeEase", "part", "property:property seconds:number [curve:curve] [delay:number]", "this property glides to each new value" },
    { "animation", "createAnimation", "", "name:new seconds:number [repeat:one(once,loop,swing)]", "an animation; its keys follow" },
    { "animation", "addAnimationKey", "", "property:property time:number value:number [curve:curve]", "the property has this value at that time; the curve leads there from the key before" },
    { "animation", "addAnimationPoint", "", "time:number x:number y:number [turns:flag]", "it goes past there at that time, in a smooth curve through all its points; turns 1: it looks where it goes" },
    { "animation", "addAnimationSound", "", "time:number sound:sound", "a sound that Sound.addSound has declared" },
    { "animation", "playAnimationOn", "part", "animation:animation event:event", "it begins with that event" },
    { "animation", "playAnimationIf", "part", "animation:animation when:calculation", "it begins when this becomes true; a loop goes on for as long as it is" },
    { "animation", "setNodeInAnimation", "part", "animation:animation", "how it comes, in place of a fade" },
    { "animation", "setNodeOutAnimation", "part", "animation:animation", "how it goes" },
    { "animation", "addNodeSway", "part", "strength:number [seconds:number]", "it lags behind when he turns his head" },
    { "animation", "addNodeShake", "part", "event:event strength:number [seconds:number]", "it trembles with that event" },
    { "animation", "setNodeStagger", "part", "seconds:number", "what is in it comes one after the other" },
    { "animation", "setTextNodeRoll", "text", "seconds:number", "its numbers run to each new value" },
    { "animation", "setNodeReveal", "part", "way:one(left,right,up,down,middle,fold,scan,iris,dots) [value:calculation]", "how it is uncovered while its Reveal goes from 0 to 1, by this calculation or by an animation" },
    { "animation", "setTextNodeReel", "text", "seconds:number", "a digit that becomes another one runs through, as on a meter" },
    { "animation", "setTextNodeWave", "text", "height:number [seconds:number]", "its letters go up and down, one after the other" },
    { "animation", "setTextNodeDecode", "text", "seconds:number", "new words come out of others, from the left on" },
    { "animation", "setTextNodeType", "text", "letters:number", "it is typed, so many letters in a second" },

    { "sounds", "setNodeSound", "part", "when:one(show,hide,change) sound:sound", "heard when it comes, when it goes, or when what it shows changes" },
    { "sounds", "setNodeSoundOn", "part", "event:event sound:sound", "heard with that event, while the part is seen" },
    { "sounds", "setNodeSoundWhen", "part", "when:calculation sound:sound", "heard again and again for as long as this is true and the part is seen" },
    { "sounds", "setNodeSoundVolume", "part", "value:calculation", "how loud its sounds are, 1 as they are declared" },
    { "sounds", "setNodeSoundPitch", "part", "value:calculation", "how high, 0.3 to 2" },
    { "sounds", "setNodeSoundPan", "part", "side:words", "from which side: auto, where the part is on the screen, or a calculation from -1, left, to 1, right; a file with one channel" },
    { "sounds", "setNodeSoundGap", "part", "seconds:number", "the same sound does not begin again earlier" },
    { "sounds", "setNodeSoundRank", "part", "rank:whole", "0 to 100: while one with a higher rank is heard none of the others begins" },

    { "drawing", "setTextNodeText", "text", "words:words", "words with variables in them: \"{SpeedKmh:%d} km/h\"" },
    { "drawing", "setTextNodeFont", "text", "file:font size:number", "a .ttf or .otf of the mod, sharp in every size" },
    { "drawing", "setNodeTint", "part", "colour:colour", "all of it takes on this colour" },
    { "drawing", "setNodeGradient", "part", "first:colour second:colour [third:colour] [fourth:colour]", "two: from left to right; four: left top, right top, right bottom, left bottom" },
    { "drawing", "setNodeMask", "part", "file:picture", "only what lies under the picture is seen; \"{Weapon1Icon}\": a variable says which, and without a picture nothing of the part is seen" },
    { "drawing", "setGameTexture", "", "name:words file:picture", "a picture whose name the game of 2005 has fixed: this file in its place; with / at the end of both, all of a folder" },
    { "drawing", "createRingNode", "", "parent:part name:new x:number y:number radius:number thickness:number", "a ring, or a part of one; x y is its middle" },
    { "drawing", "setRingNodeArc", "ring", "from:number to:number", "degrees, clockwise from the top" },
    { "drawing", "setRingNodeValue", "ring", "value:calculation", "how much of it is filled, 0 to 1" },
    { "drawing", "setRingNodeParts", "ring", "count:whole [gap:number]", "cut into so many parts" },
    { "drawing", "setRingNodeBack", "ring", "colour:colour", "what is not filled; without this it is not there" },
    { "drawing", "setRingNodeThickness", "ring", "thickness:number", "how thick it is; thicker than its radius: a disc" },
    { "drawing", "createLineNode", "", "parent:part name:new x:number y:number x2:number y2:number [thickness:number]", "a line" },
    { "drawing", "addLineNodePoint", "line", "x:number y:number", "and on to there" },
    { "drawing", "setLineNodeArrow", "line", "size:number", "with a head at its end" },
    { "drawing", "createGraphNode", "", "parent:part name:new x:number y:number width:number height:number", "the course of a value" },
    { "drawing", "setGraphNodeValue", "graph", "value:calculation least:number most:number seconds:number", "which one, between what, and how far back" },
    { "drawing", "setGraphNodeLine", "graph", "thickness:number [filled:number]", "how thick its line is, and how much is seen of the surface under it, 0 to 1" },
    { "drawing", "setNodePieces", "part", "count:whole [gap:number]", "a bar or a picture cut into so many pieces, along its longer side" },
    { "drawing", "createPanelNode", "", "parent:part name:new x:number y:number width:number height:number [radius:number]", "a sheet with round corners; setNodeColor gives it its colour" },
    { "drawing", "setPanelNodeBorder", "panel", "colour:colour [thickness:number]", "a line around it" },
    { "drawing", "createFrameNode", "", "parent:part name:new x:number y:number width:number height:number [corner:number] [thickness:number]", "four corners; long enough to meet: a whole frame" },
    { "drawing", "setFrameNodeCorner", "frame", "corner:number [thickness:number]", "how long its corners are" },
    { "drawing", "createTapeNode", "", "parent:part name:new x:number y:number width:number height:number", "a scale that runs past its middle: a heading, a speed, a height; higher than wide: it stands upright" },
    { "drawing", "setTapeNodeValue", "tape", "value:calculation span:number step:number [turn:number]", "what it shows, how much of it is seen, from one long stroke to the next; turn 360: it begins again there" },
    { "drawing", "setTapeNodeStrokes", "tape", "between:whole [thickness:number]", "so many short strokes between two long ones" },
    { "drawing", "setTapeNodeNames", "tape", "first:words [others:rest]", "words for the long strokes, the first at 0: N E S W; more than ten between quotation marks; else their numbers" },
    { "drawing", "setTapeNodeFont", "tape", "file:font size:number", "of its numbers" },
    { "drawing", "createCameraNode", "", "parent:part name:new x:number y:number width:number height:number [camera:words]", "what a camera of the map or of his vehicle sees: docs/screens.md" },
    { "drawing", "setCameraNodeName", "camera", "camera:words", "which camera, words with variables in them: {ScreenCamera} is the one of the screen before him" },
    { "drawing", "createSpriteNode", "", "parent:part name:new x:number y:number width:number height:number", "a picture that moves" },
    { "drawing", "setSpriteNodeSheet", "sprite", "file:picture columns:whole rows:whole rate:number [repeat:one(once,loop)]", "its pictures lie beside each other in one file; so many of them in a second" },

    { "layers", "createLayerNode", "", "parent:part name:new", "a group for what is disturbed, or shown in the world, as a whole" },
    { "layers", "setLayerNodeEffect", "part", "effect:one(glitch,scan,ghost,curve,blur,blocks,lost,roll,split,grey,lines,snow,freeze) value:calculation", "how strong, 0 to 1: a torn picture, a bright band that runs down, a ghost beside it, the glass of an old screen, a blur, squares that go astray, squares that are lost, a picture that rolls, colours beside each other, no colours, the lines of an old screen, snow, a picture that stands still" },
    { "layers", "setLayerNodeDisplay", "layer", "", "it is seen on the screens of the world that name it, ObjectTemplate.screen.layer, and no longer over the view" },
    { "layers", "setLayerNodeZone", "layer", "left:whole top:whole width:whole height:whole", "only that part of the texture, in the dots of its file from the left top: a cockpit has all its displays in one picture" },
    { "layers", "setLayerNodeRate", "layer", "times:number", "so many times in a second it is drawn anew, 0: in every picture" },
    { "layers", "setLayerNodeScreen", "layer", "texture:words width:whole height:whole", "it is seen on that texture of an object in the world, and no longer over the view" },

    { "look", "setNodeFeel", "part", "[on:flag]", "with all that is in it, it goes along with his head and with what hits him: curve, glow, fringe, shadow and sway of setHudEffect, Shake, Kick, Drop, Glitch, Split, Ghost, Flicker and Dark of setHitEffect. Nothing else of the HUD does: a sight stays where he aims" },
    { "look", "setHudLook", "", "how:one(flat,glass)", "glass: the parts with setNodeFeel on the inside of a visor, with a glow, a shadow under them and fringes of colour towards the edges; flat: as they are drawn" },
    { "look", "setHudEffect", "", "effect:one(curve,glow,fringe,shadow,sway,blur,grey,heat,dark,drops,dust,tint) value:calculation [colour:colour]", "how strong, 0 to 1. Of the parts with setNodeFeel: curve, glow, fringe, shadow, and how far they lag behind his head; of the world behind the HUD: out of focus, without colours, trembling air, dark corners, drops and dust on the visor, a colour over all" },
    { "look", "setNametagShowIf", "", "kind:one(players,orders,flags,things) when:calculation", "what the game itself draws into the world is there only while this is true: names, orders, flags, boxes and mines; for a HUD that shows them itself, by setNodeAnchorTo" },
    { "look", "setKillTexts", "", "when:calculation", "the lines of who has killed whom come into the list of messages only while this is true: for a HUD that shows them itself, by the list Kills" },
    { "look", "setHudPages", "", "count:whole", "a key of the player turns HudPage from 1 to so many and back to 1: for setNodeShowIf" },
    { "look", "setNodeGlass", "part", "[strong:number] [dark:number] [radius:number] [border:number]", "a sheet of glass behind it: what lies behind is out of focus and darker" },
    { "hits", "setHitEffect", "", "hit:one(Any,Bullet,Burst,Explosion,Head,Fall,Vehicle) effect:one(Shake,Kick,Drop,Glitch,Split,Ghost,Flicker,Dark,Edge,Side,Crack,Spark,Blur,Grey,Heat,White) [strength:calculation] [seconds:number]", "what he feels of such a hit: 1 is as strong as it is meant, 0 is nothing, and more the more it has cost him; Any is for all that have no line of their own" },
    { "hits", "setHitPicture", "", "file:picture", "of Crack, in place of the lines that OpenBF2 draws" },

    { "models", "beginModel", "", "name:new [values:rest]", "all lines up to endModel are of a model: Name=\"Tank\" Colour=\"White\" are its values, $Name in its lines" },
    { "models", "endModel", "", "", "the model is complete" },
    { "models", "addModelValues", "", "sheet:new values:rest", "values on lines of their own, as many lines as you like: the name of the sheet stands for all of them behind beginModel, createModelNode and addModelValues" },
    { "models", "createModelNode", "", "parent:part name:new model:model [values:rest]", "the parts of a model, with values of its own" },
    { "models", "createRepeatNode", "", "parent:part name:new model:model list:list [most:whole]", "the model once for each: Squad, Seats, Weapons, Flags, Contacts, Marks, Visions, Kills or a number; $Index is which" },

    { "tools", "help", "", "[command:words]", "all of these, or one" },
    { "tools", "variables", "", "[part:words]", "the variables with these letters in their name, and what they are now" },
    { "tools", "hold", "", "name:variable [value:words]", "it has this value from now on, whatever happens in the game; without one it has its own again" },
    { "tools", "events", "", "", "the events, and when each was last" },
    { "tools", "outline", "", "on:flag", "every part that is seen gets a frame and its name" },
    { "tools", "record", "", "seconds:number [file:file]", "keeps all variables for so long; the editor plays them again" },
    { "tools", "replay", "", "file:file", "plays them again here; an empty name ends it" },
    { "tools", "cost", "", "", "what the HUD costs, and its dearest parts" },
};

std::string lowered(std::string text)
{
    for (char& one : text)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    return text;
}

int apart(const std::string& a, const std::string& b)
{
    std::vector<int> row(b.size() + 1);
    for (size_t j = 0; j < row.size(); ++j)
        row[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i)
    {
        int corner = row[0];
        row[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); ++j)
        {
            const int above = row[j];
            row[j] = std::min(std::min(above, row[j - 1]) + 1, corner + (a[i - 1] == b[j - 1] ? 0 : 1));
            corner = above;
        }
    }
    return row.back();
}

Wants kindOf(const std::string& word)
{
    static const struct { const char* name; Wants wants; } kinds[] = {
        { "number", Wants::Number }, { "whole", Wants::Whole }, { "flag", Wants::Flag }, { "new", Wants::New }, { "part", Wants::Part }, { "calculation", Wants::Calculation },
        { "words", Wants::Words }, { "colour", Wants::Colour }, { "picture", Wants::Picture }, { "font", Wants::Font }, { "sound", Wants::Sound }, { "file", Wants::File },
        { "event", Wants::Event }, { "animation", Wants::Animation }, { "model", Wants::Model }, { "list", Wants::List }, { "variable", Wants::Variable },
        { "property", Wants::Property }, { "curve", Wants::Curve }, { "rest", Wants::Rest } };
    for (const auto& kind : kinds)
        if (word == kind.name)
            return kind.wants;
    return Wants::One;
}

std::vector<Argument> read(const std::string& text)
{
    std::vector<Argument> out;
    for (size_t at = 0; at < text.size();)
    {
        const size_t end = std::min(text.find(' ', at), text.size());
        std::string  word = text.substr(at, end - at);
        at = end + 1;
        Argument one;
        if (word[0] == '[')
        {
            one.optional = true;
            word = word.substr(1, word.size() - 2);
        }
        const size_t colon = word.find(':');
        one.name = word.substr(0, colon);
        const std::string kind = word.substr(colon + 1);
        one.wants = kindOf(kind);
        if (one.wants == Wants::One)
            for (size_t from = kind.find('(') + 1; from < kind.size();)
            {
                const size_t to = std::min(kind.find(',', from), kind.size() - 1);
                one.choices.push_back(kind.substr(from, to - from));
                from = to + 1;
            }
        out.push_back(one);
    }
    return out;
}

std::string joined(const std::vector<std::string>& words)
{
    std::string out;
    for (size_t i = 0; i < words.size(); ++i)
        out += (i ? i + 1 == words.size() ? " or " : ", " : "") + words[i];
    return out;
}

} // anonymous namespace

const std::vector<Command>& commands()
{
    static const std::vector<Command> all = [] {
        std::vector<Command> out;
        for (const Row& row : kRows)
        {
            Command one;
            one.group = row.group;
            one.name = row.name;
            one.of = row.of;
            one.arguments = read(row.wants);
            one.about = row.about;
            out.push_back(one);
        }
        return out;
    }();
    return all;
}

const Command* command(const std::string& name)
{
    const std::string low = lowered(name);
    for (const Command& one : commands())
        if (lowered(one.name) == low)
            return &one;
    return nullptr;
}

std::string nearest(const std::string& name, const std::vector<std::string>& among)
{
    const std::string  low = lowered(name);
    const std::string* best = nullptr;
    int                least = static_cast<int>(std::max<size_t>(2, low.size() / 3)) + 1;
    for (const std::string& one : among)
    {
        const std::string other = lowered(one);
        if (static_cast<int>(other.size() > low.size() ? other.size() - low.size() : low.size() - other.size()) >= least)
            continue;
        const int far = apart(low, other);
        if (far < least)
        {
            least = far;
            best = &one;
        }
    }
    return best ? *best : std::string();
}

std::string Command::form() const
{
    std::string out = name;
    for (const Argument& one : arguments)
        out += one.optional ? " [" + one.name + "]" : " " + one.name;
    return out;
}

bool number(const std::string& word, double& out)
{
    size_t at = 0;
    const bool below = !word.empty() && word[0] == '-';
    if (below || (!word.empty() && word[0] == '+'))
        ++at;
    double value = 0.0, scale = 1.0;
    bool   digit = false, point = false;
    for (; at < word.size(); ++at)
    {
        if (word[at] == '.' && !point)
            point = true;
        else if (word[at] >= '0' && word[at] <= '9')
        {
            digit = true;
            value = value * 10.0 + (word[at] - '0');
            if (point)
                scale *= 10.0;
        }
        else
            return false;
    }
    if (digit)
        out = (below ? -value : value) / scale;
    return digit;
}

bool fits(const Command& command, const std::vector<std::string>& words, std::string& complaint)
{
    complaint.clear();
    size_t least = 0;
    bool   rest = false;
    for (const Argument& one : command.arguments)
    {
        least += one.optional ? 0 : 1;
        rest = rest || one.wants == Wants::Rest;
    }
    if (words.size() < least || (words.size() > command.arguments.size() && !rest))
    {
        complaint = "it is hudBuilder." + command.form();
        return false;
    }
    for (size_t i = 0; i < words.size() && i < command.arguments.size(); ++i)
    {
        const Argument&    one = command.arguments[i];
        const std::string& word = words[i];
        const auto         bad = [&](const std::string& what) { return complaint = "\"" + word + "\" should be " + what + " (" + one.name + ")", false; };
        double             value = 0.0;
        switch (one.wants)
        {
        case Wants::Number:
            if (!number(word, value))
                return bad("a number");
            break;
        case Wants::Whole:
            if (!number(word, value) || value != std::floor(value))
                return bad("a whole number");
            break;
        case Wants::Flag:
            if (word != "0" && word != "1")
                return bad("0 or 1");
            break;
        case Wants::New:
            if (word.empty() || !std::strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_$", word[0]) ||
                word.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_$") != std::string::npos)
                return bad("a name of letters, digits and _");
            break;
        case Wants::One:
        {
            const std::string low = lowered(word);
            if (std::none_of(one.choices.begin(), one.choices.end(), [&](const std::string& choice) { return lowered(choice) == low; }))
                return bad(joined(one.choices));
            break;
        }
        case Wants::Property:
        {
            Property property;
            if (!propertyNamed(word, property))
            {
                std::vector<std::string> names;
                for (int k = 0; k < static_cast<int>(Property::Count); ++k)
                    names.push_back(propertyName(static_cast<Property>(k)));
                const std::string meant = nearest(word, names);
                return bad(meant.empty() ? joined(names) : "a property; is it \"" + meant + "\"?");
            }
            break;
        }
        case Wants::Curve:
        {
            Curve curve;
            if (!curveNamed(word, curve))
            {
                std::vector<std::string> names;
                for (int k = 0; k < static_cast<int>(Curve::Count); ++k)
                    names.push_back(curveName(static_cast<Curve>(k)));
                return bad(joined(names));
            }
            break;
        }
        default:
            if (word.empty() && !one.optional && one.wants != Wants::Words && one.wants != Wants::File)
                return complaint = "the " + one.name + " is missing: hudBuilder." + command.form(), false;
            break;
        }
    }
    return true;
}

std::string help(const std::string& name)
{
    std::string out;
    if (!name.empty())
    {
        const Command* const one = command(name);
        if (!one)
        {
            std::vector<std::string> names;
            for (const Command& other : commands())
                names.push_back(other.name);
            const std::string meant = nearest(name, names);
            return "OpenBF2 adds no hudBuilder." + name + (meant.empty() ? "" : "; is it " + meant + "?");
        }
        out = "hudBuilder." + one->form() + "\n" + one->about;
        for (const Argument& argument : one->arguments)
            if (argument.wants == Wants::One)
                out += "\n" + argument.name + ": " + joined(argument.choices);
        return out;
    }
    std::string group;
    for (const Command& one : commands())
    {
        if (one.group != group)
            out += (out.empty() ? "" : "\n") + (group = one.group) + "\n";
        out += "  " + one.form() + "\n";
    }
    return out;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

// [CHOSEN, not recovered] See EffectEngine.h.
#include "EffectEngine.h"

#include "EffectBench.h"
#include "EffectBook.h"
#include "EffectMoments.h"
#include "EffectRounds.h"
#include "EffectStore.h"
#include "EffectVeils.h"
#include "TracerLights.h"

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/EventManager.h"
#include "../../Core/Ids.h"
#include "../../IO/Console/Console.h"
#include "../../RendMisc/TracerViews.h"
#include "../../Core/ConsoleObject.h"
#include "../../Core/WeakPtr.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTemplateUtil.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../Functions/FunctionEngine.h"
#include "../Smoke/SmokeRooms.h"
#include "../Objects/Projectiles/SmokeClouds.h"
#include "../Functions/ModLog.h"
#include "../Lamps/TryNight.h"
#include "../IEventListener.h"
#include "../IGameLogic.h"
#include "../Objects/Base/BundleTemplate.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/Projectiles/GenericProjectile.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <unordered_map>
#include <vector>

#include <sys/stat.h>

namespace dice {
namespace hfe {
namespace effects {

namespace {

Store& store()
{
    static Store one;
    return one;
}

std::string lower(std::string word)
{
    for (std::string::iterator c = word.begin(); c != word.end(); ++c)
        if (*c >= 'A' && *c <= 'Z') *c = static_cast<char>(*c + 32);
    return word;
}

unsigned kindOf(const world::IObjectTemplate* made)
{
    return made && world::objectTemplateManager ? effects::kindOf(world::objectTemplateManager->getClassNameFromTemplateClassID(made->getClassID())) : 0u;
}

#if !DEDICATED

const std::size_t kMostAtOnce = 24;             // effects that begin in one picture because another one asks for them

struct Asked { std::string effect; Vec3 at, up; };

struct State
{
    std::vector<Asked> asked;
    std::string        file;                    // that openbf2.effects.load has read
    long long          written = 0;
    std::map<std::string, std::map<std::string, std::string> > lines;       // what it said last: of each template, by its lines in small letters
    float              looked = 0.0f;           // seconds since it was looked at
    float              scale = 1.0f;            // Large
    std::unordered_map<const void*, WeakPtr<world::IObject> > carriers;     // of the sources, once some sprite has a beam or is driven by what carries it
};
State s;

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (!data)
            return;
        if (id == kEffectLinesEvent)
        {
            EffectLinesAsk& ask = *static_cast<EffectLinesAsk*>(data);
            const bool on = functions::on(functions::EffectsLines) && ask.size == sizeof(EffectLines);
            ask.version = store().version() * 2u + (on ? 1u : 0u);
            ask.lines = on && ask.name ? store().lines(ask.name) : 0;
        }
        else if (id == kEffectRayEvent)
        {
            EffectRay& ray = *static_cast<EffectRay*>(data);
            const std::unordered_map<const void*, WeakPtr<world::IObject> >::iterator its = s.carriers.find(ray.source);
            ray.free = freeWay(ray.from, ray.way, its != s.carriers.end() ? its->second.get() : 0);
        }
        else if (id == kEffectDriveEvent)
        {
            EffectDriveAsk& ask = *static_cast<EffectDriveAsk*>(data);
            const std::unordered_map<const void*, WeakPtr<world::IObject> >::iterator its = s.carriers.find(ask.source);
            if (its != s.carriers.end() && its->second.get()) ask.is = measured(*its->second.get(), ask.by);
        }
        else if (id == kEffectRoomEvent)
            world::smoke::roomFor(*static_cast<EffectRoomAsk*>(data));
        else if (id == kTracersEvent)
            tracerlights::answer(*static_cast<TracersAsk*>(data));
        else if (id == kEffectScaleEvent)
            static_cast<EffectScaleAsk*>(data)->scale = s.scale;
        else if (id == kEffectChainEvent && s.asked.size() < 256)
        {
            const EffectChain& chain = *static_cast<const EffectChain*>(data);
            const Asked one = { chain.effect, chain.at, chain.up };
            s.asked.push_back(one);             // it is on its way through the sources of the effects: not now
        }
    }
} s_answers;
bool s_answering = false;

long long lastWritten(const std::string& file)
{
#if defined(_WIN32)
    struct _stat64 about;
    const bool     there = _stat64(file.c_str(), &about) == 0;
#else
    struct stat about;
    const bool  there = ::stat(file.c_str(), &about) == 0;
#endif
    return there ? static_cast<long long>(about.st_mtime) * 1000 + about.st_size % 1000 : -1;
}

std::string said(const std::string& line)
{
    std::string answer;
    io::mainConsole->executeLine(line + "\n", answer, false, false, false, false, true);
    return answer;
}

// Everything of it that a file adds to, so that reading the file again does not have it twice.
void forget(world::IObjectTemplate* made)
{
    store().forget(made->getName());
    if (effects::kindOf(world::objectTemplateManager->getClassNameFromTemplateClassID(made->getClassID())) == Bundle)
    {
        world::BundleTemplate* const bundle = static_cast<world::BundleTemplate*>(made);
        for (int left = bundle->getNoTemplates(); left > 0; --left)
            bundle->removeTemplate(left - 1);
    }
}

// The lines "ObjectTemplate.", and no others: a file may lie anywhere on this computer.
bool read(const std::string& file, int& lines, int& things, std::string& complaint)
{
    std::ifstream in(file.c_str());
    if (!in)
    {
        complaint = "there is no file " + file;
        return false;
    }
    world::IObjectTemplate* const before = world::getActiveTemplate(world::CID_ObjectTemplate);
    std::set<std::string> known;
    std::map<std::string, std::map<std::string, std::string> > now;
    std::string of;                             // the template that the lines are about
    bool left = false;                          // between beginRem and endRem
    int at = 0;
    lines = things = 0;
    for (std::string text; std::getline(in, text); )
    {
        ++at;
        std::istringstream words(text);
        std::string head, kind, name;
        words >> head;
        const std::string small = lower(head);
        if (small == "beginrem") left = true;
        if (left) { left = small != "endrem"; continue; }
        if (small.empty() || small == "rem") continue;
        if (small.compare(0, 15, "objecttemplate.") != 0)
        {
            if (complaint.empty()) complaint = "line " + std::to_string(at) + " is left out, " + head + ": only ObjectTemplate. is read";
            continue;
        }
        if (small == "objecttemplate.create" || small == "objecttemplate.activesafe")
        {
            words >> kind >> name;
            world::IObjectTemplate* const made = world::objectTemplateManager->getTemplate(name);
            if (made && known.insert(lower(name)).second)
            {
                forget(made);
                ++things;
            }
            text = (made ? "ObjectTemplate.activeSafe " : "ObjectTemplate.create ") + kind + " " + name;
            if (!made) { known.insert(lower(name)); ++things; }
            of = kind + " " + name;
        }
        else if (!of.empty())
            now[of][small.substr(15)] = text;
        std::string answer = said(text);
        if (!name.empty())                      // it answers with the place of the template in memory
            answer = world::objectTemplateManager->getTemplate(name) ? std::string() : "the game makes no " + kind + " " + name;
        ++lines;
        if (!answer.empty() && complaint.empty())
            complaint = "line " + std::to_string(at) + ": " + answer;
    }
    // A line that is not there any more: the template goes back to what it is without.
    for (const auto& thing : s.lines)
        for (const auto& line : thing.second)
        {
            const Line* const known = now.count(thing.first) && !now[thing.first].count(line.first) ? effects::line(line.first, effects::kindOf(thing.first.substr(0, thing.first.find(' ')))) : 0;
            if (!known || known->ours || known->adds || known->first.empty())
                continue;                       // ours are forgotten each time, and what adds up is taken away: forget()
            said("ObjectTemplate.activeSafe " + thing.first);
            said("ObjectTemplate." + known->name + " " + known->first);
        }
    s.lines.swap(now);
    if (before)
        said("ObjectTemplate.activeSafe " + world::objectTemplateManager->getClassNameFromTemplateClassID(before->getClassID()) + " " + before->getName());
    return true;
}

#endif

// ObjectTemplate.fx.<line>, for the template that is being written.
class Said : public ConsoleObjectBaseImpl
{
public:
    explicit Said(const std::string& name) : m_name(name)
    {
        m_objectName = "ObjectTemplate";
        m_functionName = m_name.c_str();
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 10;
        m_returnType = "std::string";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return world::getActiveTemplate(world::CID_ObjectTemplate) != 0; }
    void executeObjectMethod() override
    {
        world::IObjectTemplate* const made = world::getActiveTemplate(world::CID_ObjectTemplate);
        if (!made)
            return;
        std::vector<std::string> words;
        std::string              complaint;
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        if (!store().say(made->getName(), kindOf(made), m_name, words, complaint))
            modlog::wrong("%s: ObjectTemplate.%s of %s: %s", modlog::where().c_str(), m_name.c_str(), made->getName().c_str(), complaint.c_str());
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    const std::string m_name;
};

// openbf2.effects.replace <old> <new> [meshes]; openbf2.effects.barrel <effect> [shots] [seconds]; openbf2.effects.load <file>; openbf2.effects.play <effect> [metres] [metres a second] [seconds until the next]; openbf2.effects.stop
class Order : public ConsoleObjectBaseImpl
{
public:
    enum What { Replace, Load, Play, Stop, Barrel, Smoke, SmokeLog, SmokeWatch, Cover, Night, Tracers };
    Order(What what, const char* name, int least, int most) : m_what(what)
    {
        m_objectName = "openbf2";
        m_functionName = name;
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = least;
        m_maxNoArgs = most;
        m_returnType = "std::string";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return true; }
    void executeObjectMethod() override
    {
        m_answer.clear();
        if (m_what == SmokeLog)
            world::smoke::log(std::atoi(m_args[0]->c_str()));
        else if (m_what == SmokeWatch)
            world::smoke::watch(*m_args[0] != "0");
        else if (m_what == Smoke)
        {
#if DEDICATED
            Vec3 at = { 0.0f, 0.0f, 0.0f };
            const bool said = m_argCount > 1 && std::sscanf(m_args[1]->c_str(), "%f/%f/%f", &at.x, &at.y, &at.z) == 3;
            m_answer = said ? world::smoke::place(*m_args[0], at) : std::string("a server has no eyes: say the place, x/y/z");
#else
            m_answer = smoke(*m_args[0], m_argCount > 1 ? *m_args[1] : std::string("12"));
#endif
        }
        else if (m_what == Cover)
        {
            double depth = 0.0;
            if (number(*m_args[1], depth) && depth >= 0.0 && depth <= 4.0) cover(*m_args[0], static_cast<float>(depth));
            else modlog::wrong("openbf2.effects.cover %s %s: the second is a number from 0 to 4", m_args[0]->c_str(), m_args[1]->c_str());
        }
        else if (m_what == Replace)
        {
            std::string complaint;
            const bool meshes = m_argCount > 2 && lower(*m_args[2]) == "meshes";
            if (m_argCount > 2 && !meshes)
                modlog::wrong("%s: openbf2.effects.replace %s %s %s: only the word meshes can stand there", modlog::where().c_str(), m_args[0]->c_str(), m_args[1]->c_str(), m_args[2]->c_str());
            if (!store().replace(*m_args[0], *m_args[1], meshes, complaint))
                modlog::wrong("%s: openbf2.effects.replace %s %s: %s", modlog::where().c_str(), m_args[0]->c_str(), m_args[1]->c_str(), complaint.c_str());
        }
        else if (m_what == Barrel)
        {
            double shots = 25.0, cools = 8.0;
            if ((m_argCount > 1 && !number(*m_args[1], shots)) || (m_argCount > 2 && !number(*m_args[2], cools)))
                modlog::wrong("%s: openbf2.effects.barrel %s: an effect, how many shots, how many seconds", modlog::where().c_str(), m_args[0]->c_str());
            store().everyBarrel(*m_args[0], static_cast<int>(shots), static_cast<float>(cools));
        }
#if !DEDICATED
        else if (m_what == Load)
        {
            std::string file = *m_args[0];          // the folder of the game has a space in its name
            for (int i = 1; i < m_argCount; ++i) file += " " + *m_args[i];
            m_answer = load(file);
        }
        else if (m_what == Stop)
        {
            stop();
            tracerlights::stop();
        }
        else if (m_what == Tracers)
        {
            Vec3   from = { 0.0f, 0.0f, 0.0f }, to = from;
            double speed = 800.0, every = 0.0;
            if (std::sscanf(m_args[1]->c_str(), "%f/%f/%f", &from.x, &from.y, &from.z) != 3 || std::sscanf(m_args[2]->c_str(), "%f/%f/%f", &to.x, &to.y, &to.z) != 3
                || (m_argCount > 3 && !number(*m_args[3], speed)) || (m_argCount > 4 && !number(*m_args[4], every)))
                m_answer = "openbf2.effects.tracer <round or tracerTemplate> <x/y/z> <x/y/z> [metres a second] [seconds until the next]";
            else
                m_answer = tracerlights::play(*m_args[0], from, to, static_cast<float>(speed), static_cast<float>(every));
        }
        else if (m_what == Night)
            m_answer = lamps::tryNight(*m_args[0] != "0");
        else
        {
            Trial trial;
            trial.effect = *m_args[0];
            float* const numbers[3] = { &trial.ahead, &trial.speed, &trial.every };
            trial.fixed = m_argCount > 1 && std::sscanf(m_args[1]->c_str(), "%f/%f/%f", &trial.at[0], &trial.at[1], &trial.at[2]) == 3;
            for (int i = trial.fixed ? 3 : 1; i < m_argCount && i < 4; ++i)
            {
                double value = 0.0;
                if (number(*m_args[i], value))
                    *numbers[i - 1] = static_cast<float>(value);
            }
            m_answer = play(trial);
        }
#endif
        m_hasReturnValue = !m_answer.empty();
    }
    std::string getReturnValueAsString() const override { return m_answer; }
    BF2_CC_COMMON_HOOKS

private:
    const What  m_what;
    std::string m_answer;
};

} // anonymous namespace

#if !DEDICATED
namespace {

typedef std::chrono::steady_clock Clock;
struct Shown { const world::IObject* round; Clock::time_point when; };
const world::IObject* s_round = 0;              // the next effect that is made belongs to this round
Explosion::Part       s_part = Explosion::Ground;
std::vector<Shown>    s_shown;                  // rounds of which one effect has begun in the place of two

// A round is kept for another shot once it has exploded, so this holds for half a second and until its own effect has come.
bool shown(const world::IObject* round, bool done)
{
    const Clock::time_point old = Clock::now() - std::chrono::milliseconds(500);
    bool found = false;
    for (std::size_t i = 0; i < s_shown.size(); )
    {
        const bool its = s_shown[i].round == round && s_shown[i].when >= old;
        found = found || its;
        if ((its && done) || s_shown[i].when < old)
        {
            s_shown[i] = s_shown.back();
            s_shown.pop_back();
        }
        else
            ++i;
    }
    return found;
}

} // anonymous namespace

Explosion::Explosion(const world::IObject* round, Part part)
{
    s_round = round;
    s_part = part;
}
Explosion::~Explosion() { s_round = 0; }
#endif

world::IObjectTemplate* insteadOf(const world::IObjectTemplate& effect, bool& meshes, bool& unseen)
{
    meshes = unseen = false;
    if (!functions::on(functions::EffectsLines) || !world::objectTemplateManager)
        return 0;
    const std::string* other = 0;
    std::string        named = effect.getName();
#if !DEDICATED
    const world::IObject* const round = s_round;
    s_round = 0;                                // it counts for this effect alone, not for its parts
    const bool explodes = round && store().anyPair() && round->getTemplate() && round->getTemplate()->getClassID() == world::CID_GenericProjectileTemplate;
    if (explodes && s_part == Explosion::Own)
    {
        unseen = shown(round, true);
        if (unseen) return 0;
    }
    else if (const world::IObjectTemplate* const own = explodes ? static_cast<const world::GenericProjectile*>(round)->getEndEffect() : 0)
    {
        other = store().insteadOfBoth(own->getName(), named, &meshes);
        unseen = other && shown(round, false);  // the ground may have two: where it strikes, and where it explodes
        if (unseen) return 0;
        if (other) named = own->getName() + "+" + named;
    }
    const bool both = other != 0;
#endif
    if (!other) other = store().insteadOf(effect.getName(), &meshes);
    world::IObjectTemplate* const made = other ? world::objectTemplateManager->getTemplate(*other) : 0;
    const bool stands = made && made != &effect && kindOf(made) == Bundle;
    static std::set<std::string> told;
    if (other && !stands && told.insert(lower(named)).second)
        modlog::wrong("openbf2.effects.replace %s %s: there is no effect %s; the old one plays", named.c_str(), other->c_str(), other->c_str());
#if !DEDICATED
    if (stands && both)
    {
        const Shown one = { round, Clock::now() };
        s_shown.push_back(one);
    }
#endif
    return stands ? made : 0;
}

std::string script(const std::string& thing) { return store().script(thing); }
const Habits* habits(const std::string& weapon) { return functions::on(functions::EffectsLines) ? store().habits(weapon) : 0; }
const Tracer* tracerOf(const std::string& round) { return functions::on(functions::EffectsLines) ? store().tracer(round) : 0; }
bool          anyHeat() { return functions::on(functions::EffectsLines) && store().anyHeat(); }
const Marked* markOf(const std::string& effect) { return functions::on(functions::EffectsLines) ? store().mark(effect) : 0; }
const Dust*   dustOf(const std::string& effect) { return functions::on(functions::EffectsLines) ? store().dust(effect) : 0; }
bool          anyDust() { return functions::on(functions::EffectsLines) && store().anyDust(); }
const Hides*  hidesOf(const std::string& effect) { return functions::on(functions::EffectsLines) ? store().hides(effect) : 0; }
const EffectLines* linesOf(const std::string& source) { return functions::on(functions::EffectsLines) ? store().lines(source) : 0; }
const std::string* insteadOfBoth(const std::string& round, const std::string& ground) { return functions::on(functions::EffectsLines) && store().anyPair() ? store().insteadOfBoth(round, ground) : 0; }
unsigned      habitsVersion() { return store().version() * 2u + (functions::on(functions::EffectsLines) ? 1u : 0u); }
float       scaleOf(const std::string& effect) { return functions::on(functions::EffectsLines) ? store().scale(effect) : 1.0f; }

#if !DEDICATED

Large::Large(float scale) : m_before(s.scale) { s.scale = scale; }
Large::~Large() { s.scale = m_before; }

void carried(const void* source, world::IObject& by)
{
    if (!store().anyCarried())
        return;
    if (s.carriers.size() > 4096)               // most of them are gone
        for (auto i = s.carriers.begin(); i != s.carriers.end(); ) i = i->second.get() ? std::next(i) : s.carriers.erase(i);
    s.carriers[source] = by.getWeakPtr();
}

std::string load(const std::string& file)
{
    if (!gameLogic || !gameLogic->isServer() || !io::mainConsole || !world::objectTemplateManager)
        return "only in a match of this computer";
    int lines = 0, things = 0;
    std::string complaint;
    if (!read(file, lines, things, complaint))
        return complaint;
    s.file = file;
    s.written = lastWritten(file);
    s.looked = 0.0f;
    again();
    return std::to_string(lines) + " lines about " + std::to_string(things) + " templates" + (complaint.empty() ? "" : "; " + complaint);
}

void settle(float seconds)
{
    if (!s_answering && eventManager)
        s_answering = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_answers, 0);
    std::vector<Asked> now;
    now.swap(s.asked);
    for (std::size_t i = 0; i < now.size() && i < kMostAtOnce; ++i)
        put(now[i].effect, now[i].at, now[i].up);
    moments(seconds);
    rounds(seconds);
    if (s.file.empty() || (s.looked += seconds) < 0.5f)
        return;
    s.looked = 0.0f;
    const long long written = lastWritten(s.file);
    if (written == s.written || written < 0)
        return;
    const std::string answer = load(std::string(s.file));
    modlog::note("Effects: " + s.file + " was written: " + answer);
}

void levelGone()
{
    stop();
    momentsGone();
    roundsGone();
    world::smoke::roomsGone();
    lamps::nightGone();
    s = State();
}

#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList                            list;
    static std::vector<std::unique_ptr<ConsoleObject> > made;
    if (made.empty())
    {
        for (const Line& one : lines())
            if (one.ours)
                made.push_back(std::unique_ptr<ConsoleObject>(new Said(one.name)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Replace, "effects.replace", 2, 3)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Barrel, "effects.barrel", 1, 3)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::SmokeLog, "smoke.log", 1, 1)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Smoke, "smoke.play", 1, 2)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Cover, "effects.cover", 2, 2)));
#if !DEDICATED
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Load, "effects.load", 1, 10)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Play, "effects.play", 1, 4)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Stop, "effects.stop", 0, 0)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Tracers, "effects.tracer", 3, 5)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::SmokeWatch, "smoke.watch", 1, 1)));
        made.push_back(std::unique_ptr<ConsoleObject>(new Order(Order::Night, "lamps.night", 1, 1)));
#endif
        for (const std::unique_ptr<ConsoleObject>& one : made)
            list.push_back(one.get());
    }
    return list;
}

} // namespace effects
} // namespace hfe
} // namespace dice

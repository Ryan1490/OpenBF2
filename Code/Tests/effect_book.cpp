// [CHOSEN, not recovered] docs/effects.md: the list of lines that an effect may have. Without the engine:
//   cl /EHsc /std:c++14 effect_book.cpp ..\BF2\Game\Effects\EffectBook.cpp ..\BF2\Game\Effects\EffectStore.cpp
// With a file as argument it reads lines "class name words..." from it, one each, and says which the list does not know or does not take.
#include "../BF2/Game/Effects/EffectBook.h"
#include "../BF2/Game/Effects/EffectStore.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace dice::hfe::effects;

namespace {

int g_failures = 0;

void check(bool good, const std::string& what)
{
    if (good) return;
    ++g_failures;
    std::printf("FAIL %s\n", what.c_str());
}

std::vector<std::string> words(const std::string& text)
{
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string word; in >> word; ) out.push_back(word);
    return out;
}

void takes(const char* name, const char* text, bool good)
{
    const Line* const one = line(name);
    check(one != 0, std::string("there is no ") + name);
    std::string complaint;
    if (one) check(fits(*one, words(text), complaint) == good, std::string(name) + " " + text + ": " + (good ? complaint : "should not be taken"));
}

void stores()
{
    using dice::hfe::EffectLines;
    Store store;
    std::string complaint;
    const unsigned first = store.version();
    check(store.lines("em_a") == 0, "nothing said yet");
    check(store.say("em_A", Sprite, "fx.burst", words("0 300"), complaint) && store.say("em_a", Sprite, "FX.Burst", words("0.2 50"), complaint), "two bursts: " + complaint);
    check(store.say("em_a", Sprite, "fx.shape", words("cone 34 0.8"), complaint), "shape: " + complaint);
    check(store.say("em_a", Sprite, "fx.curve", words("size 0/0.2 0.5/1"), complaint) && store.say("em_a", Sprite, "fx.curve", words("size 0/1 1/2"), complaint), "a curve takes the place of the last");
    check(store.say("em_a", Sprite, "fx.curve", words("opacity 0/1 1/0"), complaint), "a curve of another thing: " + complaint);
    check(store.say("em_a", Sprite, "fx.on", words("hit e_puff 0.25"), complaint) && store.say("em_a", Sprite, "fx.on", words("death e_ash"), complaint), "what follows");
    const EffectLines* const all = store.lines("EM_a");
    check(all && all->bursts == 2 && all->burst[1].many == 50 && all->shape == EffectLines::Cone && all->size == 34.0f && all->width == 0.8f, "as said");
    check(all && all->sizePoints == 2 && all->sizeCurve[1].value == 2.0f && all->opacityPoints == 2, "curves");
    check(all && all->chains == 2 && std::string(all->chain[0].effect) == "e_puff" && all->chain[0].when == EffectLines::Hit && all->chain[1].when == EffectLines::Death, "chains");
    check(all && dice::hfe::effectCurve(all->sizeCurve, 2, 0.5f) == 1.5f && dice::hfe::effectCurve(all->opacityCurve, 2, 2.0f) == 0.0f, "between two points");
    check(store.script("em_a") == "ObjectTemplate.fx.burst 0 300\nObjectTemplate.fx.burst 0.2 50\nObjectTemplate.fx.shape cone 34 0.8\nObjectTemplate.fx.curve size 0/1 1/2\n"
                                  "ObjectTemplate.fx.curve opacity 0/1 1/0\nObjectTemplate.fx.on hit e_puff 0.25\nObjectTemplate.fx.on death e_ash\n", "its lines: " + store.script("em_a"));
    check(!store.say("em_a", Trail, "fx.burst", words("0 3"), complaint) && !store.say("em_a", Sprite, "fx.brust", words("0 3"), complaint) && complaint.find("fx.burst") != std::string::npos, "complaints: " + complaint);
    check(!store.say("em_a", Sprite, "fx.curve", words("size 0.5/1 0.2/1"), complaint) && !store.say("em_a", Sprite, "gravity", words("1"), complaint), "backwards; and not one of ours");
    const unsigned before = store.version();
    store.forget("em_a");
    check(store.lines("em_a") == 0 && store.version() != before && store.version() != first, "forgotten");
    check(store.say("em_a", Sprite, "fx.when", words("dry"), complaint) && store.say("em_a", Sprite, "fx.when", words("day night"), complaint) && store.lines("em_a")->whens == 2
          && store.lines("em_a")->when[0] == EffectLines::Dry && store.lines("em_a")->when[1] == (EffectLines::Day | EffectLines::Night), "one state, or one of two");
    check(!store.say("em_a", Sprite, "fx.when", words("sunny"), complaint) && !store.say("em_a", Sprite, "fx.when", words(""), complaint), "no such state");
    store.forget("em_a");
    check(store.say("em_a", Sprite, "fx.drive", words("count speed 2 15 0 1"), complaint) && store.lines("em_a")->drives == 1 && store.lines("em_a")->drive[0].what == EffectLines::Count
          && store.lines("em_a")->drive[0].by == EffectLines::BySpeed && store.lines("em_a")->drive[0].to == 15.0f, "driven");
    check(!store.say("em_a", Sprite, "fx.drive", words("count speed 15 2 0 1"), complaint) && !store.say("em_a", Sprite, "fx.drive", words("colour speed 2 15 0 1"), complaint), "backwards, or nothing of the kind");
    store.forget("em_a");
    check(store.scale("e_a") == 1.0f && store.say("e_a", Bundle, "fx.scale", words("0.35"), complaint) && std::fabs(store.scale("E_A") - 0.35f) < 1e-6f && !store.say("em_a", Sprite, "fx.scale", words("2"), complaint), "smaller");
    store.forget("e_a");
    check(store.scale("e_a") == 1.0f, "as it was");
    check(!store.habits("usrif_m4") && store.say("usrif_m4", Weapon, "fx.play", words("hot e_smoke 0/0.1/0.5"), complaint) && store.say("usrif_m4", Weapon, "fx.heat", words("40"), complaint)
          && store.habits("USRIF_m4")->moments.size() == 1 && store.habits("usrif_m4")->moments[0].when == Moment::Hot && store.habits("usrif_m4")->moments[0].placed
          && store.habits("usrif_m4")->shots == 40 && store.habits("usrif_m4")->cools == 8.0f && !store.say("em_a", Sprite, "fx.play", words("hot e_smoke"), complaint), "of a weapon");
    store.everyBarrel("e_all", 30, 5.0f);
    check(store.habits("other") && store.habits("other")->moments[0].effect == "e_all" && store.habits("usrif_m4")->moments[0].effect == "e_smoke", "of every weapon but one with its own");
    store.everyBarrel("0", 0, 0.0f);
    store.forget("usrif_m4");
    check(!store.habits("other") && !store.habits("usrif_m4"), "and of none");
    check(store.say("em_a", Sprite, "fx.burst", words("0 300"), complaint) && store.lines("em_a")->bursts == 1, "read once more, once");

    store.forget("em_a");
    check(!store.anyCarried() && !store.anyHeat() && store.say("em_h", Sprite, "fx.drive", words("opacity heat 0.2 1 0 1"), complaint) && store.anyCarried() && store.anyHeat()
          && store.lines("em_h")->drive[0].by == EffectLines::ByHeat, "by the heat of a barrel");
    store.clear();
    check(!store.anyCarried() && store.say("em_a", Sprite, "fx.beam", words("300 0.05"), complaint) && store.anyCarried() && store.lines("em_a")->beam == 300.0f && store.lines("em_a")->beamWidth == 0.05f, "a beam");
    check(store.say("em_b", Sprite, "fx.fromRay", words("300"), complaint) && store.lines("em_b")->fromRay == 300.0f, "where a beam ends");
    check(store.say("em_m", Mesh, "fx.trail", words("em_smoke"), complaint) && store.lines("em_m")->trail && std::string(store.lines("em_m")->trail) == "em_smoke"
          && store.say("em_m", Mesh, "fx.on", words("hit e_dust"), complaint) && !store.say("em_a", Sprite, "fx.trail", words("em_smoke"), complaint), "pieces that smoke");
    check(!store.mark("e_a") && store.say("e_a", Bundle, "fx.mark", words("d_crater 1.5"), complaint) && store.mark("E_a") && store.mark("e_a")->decal == "d_crater" && store.mark("e_a")->times == 1.5f, "a mark");
    store.forget("e_a");
    check(!store.mark("e_a"), "and none");
    check(!store.tracer("round") && store.say("round", Round, "tracer.effect", words("e_tracer"), complaint) && store.say("round", Round, "tracer.visibleFrom", words("30"), complaint)
          && store.say("round", Round, "tracer.burn", words("2.5"), complaint) && store.say("round", Round, "tracer.ricochet", words("0.4 e_spark 20"), complaint)
          && !store.say("round", Round, "fx.beam", words("300"), complaint) && !store.say("em_a", Sprite, "tracer.burn", words("2"), complaint), "of a round");
    check(store.tracer("Round") && store.tracer("round")->effect == "e_tracer" && store.tracer("round")->visibleFrom == 30.0f && store.tracer("round")->burns == 2.5f && store.tracer("round")->ricochet == "e_spark"
          && store.tracer("round")->chance == 0.4f && store.tracer("round")->angle == 20.0f, "all of it");
    store.forget("round");
    check(!store.tracer("round"), "as it was in 2005");
    check(!store.tracer("p_tracer_y") && store.say("p_tracer_y", ItsTracer, "tracer.color", words("1/0.6/0.2 1.5"), complaint) && store.say("p_tracer_y", ItsTracer, "tracer.width", words("6"), complaint)
          && store.say("p_tracer_y", ItsTracer, "tracer.glance", words("0.3 25"), complaint) && store.say("p_tracer_y", ItsTracer, "tracer.light", words("4"), complaint)
          && !store.say("p_tracer_y", ItsTracer, "tracer.effect", words("e_tracer"), complaint), "of the tracer that rounds name");
    check(store.say("round", Round, "tracer.color", words("0/1/0"), complaint) && store.say("round", Round, "tracer.burn", words("3"), complaint), "of one of them");
    Tracer one = *store.tracer("round");
    one.addFrom(*store.tracer("p_tracer_y"));
    check(one.shines() && one.colour[1] == 1.0f && one.bright == 1.0f && one.burns == 3.0f, "its own come first");
    check(one.smoke == 0.0f && one.smokeCovers == 0.4f, "no smoke unless it is said");
    check(one.width == 6.0f && one.glances == 0.3f && one.glanceAngle == 25.0f && one.glanceSpeed == 0.4f && one.light == 4.0f && one.length == 0.02f, "and the others from the tracer");
    store.forget("round");
    store.forget("p_tracer_y");
    Tracer thin = one, thick = one, plain = one;
    thin.width = thick.width = plain.width = 16.0f; thin.light = thick.light = plain.light = 10.0f; thin.glow = thick.glow = plain.glow = 1.5f;
    thin.sized(0.22f); thick.sized(20.0f); plain.sized(1.0f);
    check(thin.width > 5.5f && thin.width < 6.5f && thin.light < 4.0f && thin.glow < 0.6f, "a thin round has a thin tracer");
    check(plain.width == 16.0f && plain.light == 10.0f && plain.glow == 1.5f, "tracerSizeModifier 1 changes nothing");
    check(thick.width == 26.0f && thick.light == 20.0f && thick.glow == 2.0f, "and a thick one is no beam");

    check(store.replace("e_old", "e_new", true, complaint) && store.insteadOf("E_OLD") && *store.insteadOf("e_old") == "e_new" && !store.insteadOf("e_new"), "replaced");
    bool meshes = false;
    check(store.insteadOf("e_old", &meshes) && meshes && !store.insteadOf("e_new", &meshes) && !meshes, "its models stay");
    check(store.replace("e_new", "e_newer", false, complaint) && *store.insteadOf("e_old") == "e_newer", "and again");
    check(!store.replace("e_newer", "e_old", false, complaint), "round in a circle");
    check(store.replace("e_old", "e_old", false, complaint) && !store.insteadOf("e_old"), "itself again");
    meshes = false;
    check(!store.anyPair() && !store.insteadOfBoth("e_exp", "e_mexp"), "no pair yet");
    check(store.replace("E_Exp+e_mexp", "e_both", true, complaint) && store.anyPair() && store.insteadOfBoth("e_exp", "E_mexp", &meshes) && *store.insteadOfBoth("e_exp", "e_mexp") == "e_both" && meshes, "one for two");
    check(!store.insteadOf("e_exp") && !store.insteadOf("e_mexp") && !store.insteadOfBoth("e_mexp", "e_exp"), "each of them alone is as it was, and so are the two the other way round");
    check(store.replace("e_exp+e_mexp", "e_exp+e_mexp", false, complaint) && !store.insteadOfBoth("e_exp", "e_mexp"), "the two again");
}

} // anonymous namespace

int main(int count, char** given)
{
    std::set<std::string> groups;
    for (const Line& one : lines())
    {
        groups.insert(one.group);
        check(one.of != 0 && (!one.about.empty() || one.group == "file") && !one.arguments.empty(), one.name + ": what it is about");
        for (const Line& other : lines())
            check(&one == &other || one.name != other.name || (one.of & other.of) == 0, one.name + ": twice for one kind");
        std::string complaint;
        if (!one.first.empty() && one.arguments.size() == 1)
            check(fits(one, std::vector<std::string>(1, one.first), complaint), one.name + ": its own first value: " + complaint);
        check(!one.ours || one.name.compare(0, 3, "fx.") == 0 || one.name.compare(0, 7, "tracer.") == 0, one.name + ": ours without fx. or tracer.");
    }
    check(groups.size() == 8, "groups");

    takes("timeToLive", "1.5", true);
    takes("timeToLive", "1.5s", false);
    takes("emitterType", "radialdirection", true);
    takes("emitterType", "Cone", false);
    takes("sizeGraph", "0/0/0/1", true);
    takes("sizeGraph", "0/0/1", false);
    takes("emitRangeX", "CRD_UNIFORM/0.2/0.5/1", true);
    takes("fx.burst", "0 300", true);
    takes("fx.burst", "0", false);
    takes("fx.burst", "0 300 5", false);
    takes("fx.burst", "0 3.5", false);
    takes("fx.burst", "0 9000", false);
    takes("fx.shape", "cone 34 0.8", true);
    takes("fx.shape", "ring", true);
    takes("fx.shape", "ball 3", false);
    takes("fx.curve", "size 0/0.2 0.3/1", true);
    takes("fx.curve", "opacity 0/0 0.1/1 0.6/0.8 1/0", true);
    takes("fx.curve", "size 0/0.2 0.3", false);
    takes("fx.curve", "size", false);
    takes("fx.curve", "colour 0/1", false);
    takes("fx.on", "hit e_small_dust 0.25 12", true);
    takes("fx.on", "hit", false);
    takes("fx.temperature", "2800 900", true);
    takes("fx.temperature", "20 900", false);

    check(line("FX.BURST") != 0, "any case of its letters");
    check(line("numPlanes", Trail) != 0 && line("numPlanes", Sprite) == 0, "a line of a trail is none of a sprite");
    check(nearest("fx.burts") == "fx.burst", "nearest of fx.burts: " + nearest("fx.burts"));
    check(nearest("emitFrequancy") == "emitFrequency", "nearest of emitFrequancy");
    check(nearest("somethingelse").empty(), "nearest of something else: " + nearest("somethingelse"));
    check(kindOf("SpriteParticleSystem") == Sprite && kindOf("GenericProjectile") == Round && kindOf("Particle") == ItsTracer && kindOf("Soldier") == 0, "kinds");
    takes("fx.beam", "300", true);
    takes("fx.beam", "300 0", false);
    takes("tracer.ricochet", "0.3 e_spark", true);
    takes("tracer.ricochet", "3 e_spark", false);
    takes("tracer.color", "1/0.5/0.2", true);
    takes("tracer.color", "red", false);
    takes("tracer.length", "3", false);
    takes("tracer.glow", "1.5 2", true);
    takes("tracer.glow", "9", false);
    takes("tracer.light", "4 2.5", true);
    takes("tracer.light", "4 30", false);
    takes("tracer.smoke", "1.5 0.2 0.4", true);
    takes("tracer.smoke", "20", false);
    takes("tracer.glance", "0.4 20 0.5 1", true);
    check(line("fx.burst")->adds && !line("fx.perMetre")->adds, "which add");
    check(line("fx.burst")->form() == "fx.burst seconds many", line("fx.burst")->form());

    stores();

    if (count > 1)
    {
        std::ifstream file(given[1]);
        std::map<std::string, int> wrong;
        int all = 0;
        for (std::string text; std::getline(file, text); )
        {
            std::vector<std::string> said = words(text);
            const unsigned of = said.empty() ? 0u : kindOf(said[0]);
            if (!of || said.size() < 2) continue;
            ++all;
            const std::string name = said[1];
            const Line* const one = line(name, of);
            std::string complaint;
            said.erase(said.begin(), said.begin() + 2);
            if (!one) ++wrong[given[0] ? "not known: " + name : name];
            else if (!fits(*one, said, complaint)) ++wrong[name + ": " + complaint];
        }
        std::printf("%d lines read\n", all);
        for (const auto& one : wrong) std::printf("%6d  %s\n", one.second, one.first.c_str());
    }
    std::printf("%u lines in the list, %d failures\n", static_cast<unsigned>(lines().size()), g_failures);
    return g_failures ? 1 : 0;
}

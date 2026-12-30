// [CHOSEN, not recovered] docs/mod-functions.md. What a mod has written about the functions that OpenBF2 adds to the game. Nothing written: the function is not there,
// and the game is the one of 2005 with its faults mended. Text and numbers alone, without the engine: Code/Tests/function_book.cpp.
#ifndef GAME_FUNCTIONS_FUNCTIONBOOK_H
#define GAME_FUNCTIONS_FUNCTIONBOOK_H

#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace functions {

// Its line after "openbf2.", from and to, whether it goes by whole numbers, and what it is: the text of openbf2.functions and of the manual. 0 is off for every one of them.
#define BF2_FUNCTIONS(ONE) \
    ONE(PagesMenu, "pages.menu", 0, 1, true, "our main menu, options, loading screen, pause and end of a round, in place of those of the mod") \
    ONE(PagesOptions, "pages.options", 0, 1, true, "a button on the main menu of the mod that opens our options") \
    ONE(PagesSpawn, "pages.spawn", 0, 1, true, "our page of the spawn, in place of the one of the mod") \
    ONE(PagesSquad, "pages.squad", 0, 1, true, "beside that page, the one of his squad: who is in it and how they are") \
    ONE(PagesArsenal, "pages.arsenal", 0, 1, true, "beside that page, the one of the weapons: what goes on them and what it changes") \
    ONE(PagesCommand, "pages.command", 0, 1, true, "the page of the commander, in place of the screen that the mod has for him") \
    ONE(PagesCareer, "pages.career", 0, 1, true, "the career of the player and its page: ranks, weapons that open, badges and medals") \
    ONE(PagesArrange, "pages.arrange", 0, 1, true, "players arrange the pages for themselves: they move, size and hide blocks") \
    ONE(HudSquadList, "hud.squadList", 0, 1, true, "while he plays, his squad at the side of the screen: who is hurt comes first") \
    ONE(HudDownScreen, "hud.downScreen", 0, 1, true, "who lies there sees how long a medic can still help him, and how to give up") \
    ONE(HudHealthLoss, "hud.healthLoss", 0, 1, true, "on the bar of his life, what he has just lost of it") \
    ONE(HudTurnToContact, "hud.turnToContact", 0, 1, true, "a key turns the gun of his seat to the contact of the radar that he looks at, as fast as it turns and without a shot") \
    ONE(HudOrderWheel, "hud.orderWheel", 0, 1, true, "a leader and a commander hold the key of the rose: a wheel of orders opens in its place") \
    ONE(HudRadioList, "hud.radioList", 0, 1, true, "what waits for the answer of a leader or a commander is a list, with a key for yes and one for no") \
    ONE(HudOrderLine, "hud.orderLine", 0, 1, true, "a leader and a commander can write an order: two letters of a squad and of a place") \
    ONE(HudSharpIcons, "hud.sharpIcons", 0, 1, true, "the small icons of the map are drawn with clean edges on every screen: the files stay as they are") \
    ONE(HudMapShells, "hud.mapShells", 0, 1, true, "the map of the HUD shows each shell of his own side where it is, with a ring where it comes down, and none of the enemy") \
    ONE(SpawnPlaceView, "spawn.placeView", 0, 1, true, "behind the page of the spawn, the place where he is going to come in") \
    ONE(SpawnFlyIn, "spawn.flyIn", 0, 1, true, "from there into the soldier, when he comes in") \
    ONE(SpawnWeaponView, "spawn.weaponView", 0, 1, true, "on that page, the thing of the kit that he has pressed stands before him in three dimensions") \
    ONE(CombatDamageNumbers, "combat.damageNumbers", 0, 1, true, "over whom he hits, how much it was; never without sv.hitIndicator") \
    ONE(CombatHurts, "combat.hurts", 0, 1, false, "who is hit is told how, by a bullet, a blast or in the head: for hudBuilder.setHitEffect") \
    ONE(CombatMissiles, "combat.missiles", 0, 1, false, "who sits in a vehicle that a missile follows is told where the missile is: for the Missile variables of a HUD") \
    ONE(CombatKillerPanel, "combat.killerPanel", 0, 1, true, "who is killed reads who did it, with what, from how far, and how much life that one has left") \
    ONE(CombatKillerView, "combat.killerView", -1, 60, true, "seconds that the dead may look at the one who has killed him; -1: until he is back") \
    ONE(KitsMixing, "kits.mixing", 0, 3, true, "what may be exchanged in a kit that has no file in Menu/KitBuilder: 1 things of the same class of both armies, 2 of the same army, 3 of both") \
    ONE(KitsAccessories, "kits.accessories", 0, 1, true, "sights, silencers and paint of Menu/Accessories on the weapons; a file there says so by itself") \
    ONE(KitsBots, "kits.bots", 0, 1, true, "bots choose among the guns that may go into their kits") \
    ONE(KitsUnlocks, "kits.unlocks", 0, 2, true, "who has the weapons that the mod unlocks: 0 who has earned them, 1 everybody, 2 the player by his career") \
    ONE(KitsWaitAfterDown, "kits.waitAfterDown", 0, 1, true, "the wait for the next life begins with the death, not when he fell") \
    ONE(KitsStaysOn, "kits.staysOn", 0, 1, true, "who has fallen is still seen with his kit on, until somebody takes it or the body is gone") \
    ONE(SquadsNameAgain, "squads.nameAgain", 0, 3600, true, "a leader can name the next one, no sooner than so many seconds after the last time") \
    ONE(SquadsIdleLeader, "squads.idleLeader", 0, 3600, true, "members can replace a leader who has done nothing for so many seconds") \
    ONE(SquadsSpawnAfter, "squads.spawnAfter", 0, 600, true, "so many seconds nobody comes in at a leader who has just been named") \
    ONE(SquadsMarks, "squads.marks", 0, 60, false, "a member points at something with a key, and his squad, bots as well, knows of it for so many seconds") \
    ONE(SquadsCameras, "squads.cameras", 0, 2, true, "who waits to come in, and a leader, look through the eyes of a mate; 2: everybody does, while he fights as well") \
    ONE(SquadsRecords, "squads.records", 0, 1, true, "a leader reads what each of his men has done in this round, and a commander what each of his side has") \
    ONE(CommandPlans, "command.plans", 0, 1, true, "a commander draws a plan of several steps, and the server sends each squad its part") \
    ONE(CommandSky, "command.sky", 0, 1, true, "his map goes over into the level itself, seen from above") \
    ONE(CommandCameras, "command.cameras", 0, 2, true, "he looks through the eyes of a soldier of his side: 1 while his satellite dish stands, 2 always") \
    ONE(CommandRange, "command.range", 0, 5000, false, "so many metres he can be away from his posts and still command; 0: everywhere") \
    ONE(CommandLinkRange, "command.linkRange", 0, 5000, false, "and so many until his radio is gone for good; 0: two and a half times as far") \
    ONE(CommandPostsNeedFlag, "command.postsNeedFlag", 0, 1, true, "a post beside a flag serves nobody as long as the other side holds that flag") \
    ONE(RadarSystem, "radar.system", 0, 1, true, "Advanced: the lines ObjectTemplate.Ability.radar... of the mod count, as they do without this line; Legacy: none of them, and every radar is that of the original game, by its radarRadius") \
    ONE(FeelShake, "feel.shake", 0, 1, true, "the view shakes by the components of a weapon, a round or a vehicle, and by who feels it: CameraShakeComp, VehicleShakeComp, CameraResponseComp") \
    ONE(FeelStun, "feel.stun", 0, 1, true, "a bomb stuns who is close, bots as well, and who lies there has a sound of his own: ExplosionStunComp, DownStateComp") \
    ONE(FeelHits, "feel.hits", 0, 1, true, "a hit throws the view and the weapon of a soldier, by where it came from and by what it took: HitReactionComp") \
    ONE(FeelSuppression, "feel.suppression", 0, 1, true, "rounds that pass close narrow the view of an enemy, and bots keep their heads down by the same numbers: ProjectileSuppressionComp, SuppressionMeterComp") \
    ONE(FeelDeath, "feel.death", 0, 1, true, "who falls sees it through his own eyes, looks about while he lies there, and leaves his body when he dies: DeathCameraComp") \
    ONE(VisionDarkness, "vision.darkness", 0, 5000, false, "a level is dark: a bot without a device for the night sees no further than so many metres, but for who has a lamp on. In its Init.con") \
    ONE(VisionBodies, "vision.bodies", 0, 1, false, "how warm a soldier is for who sees by warmth (ObjectTemplate.vision.add thermal), unless his template says so itself") \
    ONE(VisionVehicles, "vision.vehicles", 0, 1, false, "the same of a vehicle that has been running, and of a wreck") \
    ONE(ImagePresets, "image.presets", 0, 1, true, "what OpenBF2 adds to the picture is set by what the computer can do, for a player who has chosen nothing") \
    ONE(AudioMix, "audio.mix", 0, 1, true, "local sound mix, cover, ambience and volumes for radio reports on a compatible server") \
    ONE(EffectsLines, "effects.lines", 0, 1, true, "the lines ObjectTemplate.fx... of its effects count, and one effect can stand in for another: openbf2.effects.replace") \
    ONE(EffectsHide, "effects.hide", 0, 1, true, "the dust of an explosion hides who is behind it from bots, and his name from players, as much as its particles say; ObjectTemplate.fx.hides of an effect says it otherwise") \
    ONE(SmokeVolume, "smoke.volume", 0, 1, true, "smoke of a round (ObjectTemplate.smoke...) fills the room it is in, stops at the walls and hides the same from everybody, bots as well") \
    ONE(LampsMany, "lamps.many", 0, 1, true, "with Direct3D 12 every lamp, flash and fire lights what is about it, as many as there are, and walls hold it back; with Direct3D 9 the lamps are those of the original game") \
    ONE(LampsBounce, "lamps.bounce", 0, 1, true, "with Direct3D 12 walls and ground throw back the light that they get, in their colour, and a house without a light map is darker inside") \
    ONE(LampsShots, "lamps.shots", 0, 30, false, "with lamps.many, metres that a shot lights when the flame of its weapon (an effect with muzz in its name, and not silenced) has no lamp of its own; 0: none") \
    ONE(LampsFires, "lamps.fires", 0, 40, false, "with lamps.many, metres that a fire which goes on lights (an effect with fire, flame or burning in its name) when it has no lamp of its own; 0: none") \
    ONE(ImageGrass, "image.grass", 0, 1, true, "the grass of a level grows here and there, and not in the rows of the original game") \
    ONE(AnimationBodyStride, "animation.bodyStride", 0, 1, true, "use the movement clips and speeds of the mod for the legs in first person")

enum Id
{
#define BF2_ONE(id, name, least, most, whole, about) id,
    BF2_FUNCTIONS(BF2_ONE)
#undef BF2_ONE
    kFunctions
};

struct Function
{
    const char* name;
    double      least, most;
    bool        whole;
    const char* about;
};
const std::vector<Function>& all();                 // in the order of Id
int named(const std::string& name);                 // -1: there is none; "pages.menu", in any case of its letters
std::string nearest(const std::string& name);       // one that is nearly written so, or empty
std::vector<int> needs(int id);                     // without one of these nobody gets to see it; empty: it stands by itself

// Who speaks. The mod and a level say what is there, the host (a match made on the page, the settings of a server) only what becomes of it.
enum Voice { OfMod, OfLevel, OfHost, kVoices };

class Book
{
public:
    Book();

    // False: the line counts for nothing. `complaint`: what was wrong with it, also where it could be used after all.
    bool say(Voice voice, const std::string& name, const std::string& word, const std::string& where, std::string& complaint);
    void declare(Id id, double value, const std::string& where);        // a file of the mod is there that means it; a line goes before it
    void forget(Voice voice);

    bool   has(Id id) const { return m_has[id]; }
    bool   on(Id id) const { return m_value[id] != 0.0; }
    double value(Id id) const { return m_value[id]; }                   // 0 where nobody has written it
    double start(Id id) const;                                          // without the host
    std::string where(Id id) const;                                     // the line that makes it be there
    unsigned version() const { return m_version; }

    std::string text() const;                                           // all that is there, a line each, with its place
    std::vector<std::string> ignored() const;                           // what the host says about something that is not there
    std::vector<std::pair<std::string, std::string> > unseen() const;   // the place of a line that has no effect as long as another one is missing, and which

private:
    struct Said { bool is = false; double value = 0.0; std::string where; };
    void settle();

    Said     m_said[kVoices][kFunctions];
    Said     m_file[kFunctions];
    bool     m_has[kFunctions];
    double   m_value[kFunctions];
    unsigned m_version = 1;
};

} // namespace functions
} // namespace hfe
} // namespace dice

#endif // GAME_FUNCTIONS_FUNCTIONBOOK_H

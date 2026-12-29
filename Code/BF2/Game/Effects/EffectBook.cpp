// [CHOSEN, not recovered] See EffectBook.h.
#include "EffectBook.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <locale>
#include <sstream>

namespace dice {
namespace hfe {
namespace effects {

namespace {

struct Row
{
    const char* group;
    const char* name;
    unsigned    of;
    const char* wants;          // "name:kind(least,most)", in [] what can be left out, ... after what may come again; one(a,b): one of these
    const char* first;
    const char* unit;
    const char* about;
};

const unsigned kAll = Any, kSeen = Sprite | Flat | Trail | Mesh, kPictures = Sprite | Flat | Trail;

// ---- what the game of 2005 has
const Row kOld[] = {
    { "birth", "emitterType", kAll, "shape:one(Standard,Radial,RadialDirection,Box)", "Standard", "", "Standard: all at one place, along emitDirection. Radial: on a ball, away from its middle. RadialDirection: on a ball, along emitDirection. Box: in a box" },
    { "birth", "emitRadius", Sprite | Flat | Mesh | Sources, "size:place", "0/0/0", "m", "how large that ball or box is" },
    { "birth", "emitRadius", Trail, "size:place", "1/1/0", "m", "how large that ball or box is" },
    { "birth", "emitRangeX", kAll, "spread:spread", "CRD_NONE/0/0/0", "m", "how far from the middle, across" },
    { "birth", "emitRangeY", kAll, "spread:spread", "CRD_NONE/0/0/0", "m", "how far from the middle, up" },
    { "birth", "emitRangeZ", kAll, "spread:spread", "CRD_NONE/0/0/0", "m", "how far from the middle, ahead" },
    { "birth", "randomRadialDirection", kAll, "angle:number(0,360)", "360", "degrees", "how much of the circle around it" },
    { "birth", "radialDirection", kAll, "angle:number(0,360)", "0", "degrees", "where in the circle that part begins" },
    { "birth", "emitFrequency", kAll, "many:number(0,2000)", "32", "a second", "how many are born each second" },
    { "birth", "emitTime", kAll, "seconds:number(0,600)", "0", "s", "how long it makes them; 0: as long as the effect lasts" },
    { "birth", "emitDelay", kAll, "seconds:number(0,600)", "0", "s", "it begins so much later than the effect" },
    { "birth", "isLooping", kAll, "again:flag", "0", "", "after emitTime it begins again" },
    { "birth", "preWarmTime", kAll, "seconds:number(0,30)", "0", "s", "as if it had begun so long ago" },
    { "birth", "isLocalSystem", kAll, "with:flag", "0", "", "what it has made moves and turns with it" },
    { "birth", "emitPrio", kAll, "level:one(Low,Medium,High)", "High", "", "who makes less first when there are too many" },
    { "birth", "timeToLive", kAll, "seconds:number(0,120)", "4", "s", "how long each one lives" },
    { "birth", "randomTimeToLive", kAll, "seconds:number(0,120)", "0", "s", "up to so much longer" },
    { "birth", "particleSystemTemplate", Sources, "makes:thing", "", "", "what each of its particles gives off on its way" },
    { "birth", "speedFromParticle", Sources, "part:number", "0", "", "how much of its own speed it hands on" },

    { "motion", "emitDirection", kAll, "ahead:place", "0/1/0", "", "where they fly to" },
    { "motion", "randomDirectionAngle", kAll, "angles:place", "0/0/0", "degrees", "up to so much aside, about each axis" },
    { "motion", "emitSpeed", kAll, "speed:number", "0", "m/s", "how fast, at birth" },
    { "motion", "randomSpeed", kAll, "speed:number", "0", "m/s", "up to so much more or less" },
    { "motion", "emitSpeedGraph", kAll, "graph:graph", "0/0/0/1", "", "that speed over the time of the effect" },
    { "motion", "gravity", kAll, "pull:number", "-9.82", "m/s2", "below 0 it falls, above 0 it rises" },
    { "motion", "gravityGraph", kAll, "graph:graph", "0/0/0/1", "", "that pull over its life" },
    { "motion", "airResistance", kAll, "brake:number", "0", "", "how much the air slows it" },
    { "motion", "airResistanceGraph", kAll, "graph:graph", "0/0/0/1", "", "that over its life" },
    { "motion", "windAffectionFactor", kAll, "part:number(0,4)", "0", "", "how much of the wind it takes on: that of the level, of rotors and of blasts" },
    { "motion", "collisionEnable", kAll, "bounces:flag", "0", "", "it bounces off the ground below its source; a mesh off whatever is there" },
    { "motion", "collisionSpeedAlongNormal", kAll, "part:number", "0.7", "", "how much speed is left upwards after that" },
    { "motion", "collisionSpeedAlongPlane", kAll, "part:number", "0.8", "", "and along the ground" },
    { "motion", "forceToWaterSurface", kAll, "stays:flag", "0", "", "it stays on the water" },
    { "motion", "waterSurfaceOffset", kAll, "above:number", "0.03", "m", "so high above it" },
    { "motion", "rotationSpeed", Sprite | Flat, "turn:number", "0.25", "rad/s", "how fast it turns" },
    { "motion", "randomRotationSpeed", Sprite | Flat, "turn:number", "0", "rad/s", "up to so much more or less" },
    { "motion", "randomRotation", Sprite | Flat, "angle:number", "0", "rad", "how it is turned at birth, by chance, to either side: 3.15 is any way round" },
    { "motion", "rotationSpeed", Mesh | Sources, "turn:place", "0/0/0", "degrees/s", "how fast it turns about each axis" },
    { "motion", "randomRotationSpeed", Mesh | Sources, "turn:place", "0/0/0", "degrees/s", "up to so much more or less" },
    { "motion", "randomRotation", Mesh | Sources, "angles:place", "0/0/0", "degrees", "how it is turned at birth, by chance" },
    { "motion", "rotationGraph", Sprite | Flat | Mesh | Sources, "graph:graph", "0/0/0/1", "", "how fast it turns over its life" },
    { "motion", "rotationGraph", Trail, "graph:graph", "0/0/0/0", "", "how fast it turns over its life" },
    { "motion", "alignRotationToSpeed", Sprite | Flat | Mesh | Sources, "along:flag", "0", "", "its long side lies along the way it flies" },
    { "motion", "alignRotationToSpeed", Trail, "along:flag", "1", "", "its long side lies along the way it flies" },
    { "motion", "minTrailVelocity", Trail, "speed:number", "0", "m/s", "slower than that it leaves none" },

    { "look", "textureName", kPictures, "picture:picture", "", "", "its texture" },
    { "look", "geometry", Mesh, "shape:thing", "", "", "its mesh, a MeshParticleMesh" },
    { "look", "particleType", Sprite, "way:one(Sorted,Additive,PointSprite)", "Sorted", "", "Sorted: smoke and dust, which hide. Additive: fire, sparks and light, which only add" },
    { "look", "blendMode", Mesh, "way:one(AlphaBlend,Additive)", "AlphaBlend", "", "covers, or only adds light" },
    { "look", "writeZ", Mesh, "covers:flag", "0", "", "it hides what is behind it" },
    { "look", "directionalScale", Mesh, "part:number", "0", "", "how much longer it gets with its speed" },
    { "look", "drawOrder", Sprite | Mesh, "place:one(Back,Middle,Front)", "Back", "", "before or after the other parts of the effect" },
    { "look", "particleMaxSize", kSeen, "metres:number(0,200)", "1", "m", "its size at 1 of sizeGraph" },
    { "look", "randomSize", kSeen, "metres:number(0,200)", "0", "m", "up to so much larger" },
    { "look", "sizeGraph", kSeen, "graph:graph", "0/0/0/1", "", "its size over its life" },
    { "look", "transparencyGraph", kAll, "graph:graph", "0/0/0/1", "", "how much it covers over its life, 0 to 1" },
    { "look", "color1", kSeen, "colour:colour", "1/1/1", "", "its colour at birth" },
    { "look", "color2", kSeen, "colour:colour", "1/1/1", "", "and at the end" },
    { "look", "colorBlendGraph", kSeen, "graph:graph", "0/0/1/0", "", "how one goes over into the other" },
    { "look", "randomIntensity", kSeen, "part:number", "0", "", "how much darker one may be than another" },
    { "look", "lightMapIntensityOffset", kPictures, "part:number(-1,1)", "0", "", "1: as bright in the shade as in the sun; -1: twice as dark" },
    { "look", "lightMapIntensityOffset", Mesh, "part:number(-1,1)", "-1", "", "1: as bright in the shade as in the sun; -1: twice as dark" },
    { "look", "selfShadowIntensity", Sprite | Flat, "part:number", "1", "", "how bright its lower edge is, of its upper one" },
    { "look", "lightAffectionFactor", Sprite | Flat, "part:number(-1,1)", "-1", "", "how much of the light of lamps it takes on" },
    { "look", "isStaticSystem", kSeen, "stays:flag", "0", "", "its source does not move" },
    { "look", "gasCloudType", Sprite, "kind:words", "None", "", "TearGas: who breathes it is hurt and sees badly" },
    { "look", "gasCloudDamage", Sprite, "life:number", "2", "a second", "how much that takes" },
    { "look", "minGasCloudRadius", Sprite, "metres:number(0,200)", "3", "m", "how far the gas reaches at first" },
    { "look", "maxGasCloudRadius", Sprite, "metres:number(0,200)", "10", "m", "and in the end" },
    { "look", "gasCloudRadiusTime", Sprite, "seconds:number(0,120)", "3", "s", "how long it takes to get there" },
    { "look", "blurryVisionTime", Sprite, "seconds:number(0,120)", "20", "s", "how long he sees badly afterwards" },
    { "look", "blurryVisionHoldTime", Sprite, "seconds:number(0,120)", "20", "s", "and how long before that gets better" },
    { "look", "alphaCull", kSeen, "least:number(0,1)", "0.2", "", "what covers less is not drawn" },
    { "look", "pivotOffset", Sprite | Flat, "middle:pair", "0/0", "", "what it turns about, from the middle: -1 to 1" },
    { "look", "animationEnable", kPictures, "moves:flag", "0", "", "its texture is a sheet of pictures" },
    { "look", "animationSpeed", kPictures, "speed:number", "1", "a second", "how many of them it shows" },
    { "look", "animationPlayOnce", Sprite | Flat, "once:flag", "0", "", "all of them once in its life, whatever the speed" },
    { "look", "animationRandomizedStartFrame", Sprite | Flat, "chance:flag", "0", "", "each one begins with another picture" },
    { "look", "animationFrameCount", kPictures | Mark, "many:whole(0,1024)", "0", "", "how many pictures there are on the sheet" },
    { "look", "animationFrameCountX", kPictures | Mark, "many:whole(0,64)", "0", "", "how many beside each other" },
    { "look", "setAnimationFrameWidthRelative", kPictures | Mark, "part:number(0,1)", "0", "", "how wide one is, of the sheet" },
    { "look", "setAnimationFrameHeightRelative", kPictures | Mark, "part:number(0,1)", "0", "", "how high one is, of the sheet" },
    { "look", "numPlanes", Trail, "many:whole(1,3)", "3", "", "how many ribbons cross each other" },
    { "look", "fadeInFactor", Trail, "part:number(0,1)", "0", "", "it comes over so much of its length" },
    { "look", "fadeOutFactor", Trail, "part:number(0,1)", "0", "", "and goes over so much" },
    { "look", "textureTileFactor", Trail, "times:number", "1", "a m", "how often its texture comes along it" },
    { "look", "textureOffsetVelocity", Trail, "speed:number", "0", "a second", "how fast the texture runs along it" },

    { "seen", "showInFirstPerson", kAll, "seen:flag", "1", "", "by the one who has the weapon or sits in the vehicle" },
    { "seen", "showInThirdPerson", kAll, "seen:flag", "1", "", "by everybody else" },
    { "seen", "lodDistance", kAll, "far:one(Low,Medium,High)", "High", "", "how far away it is still made" },
    { "seen", "qualityLevel", kAll, "level:one(Low,Medium,High)", "Low", "", "from which setting of the effects on it is there" },
    { "seen", "nearCullingEnable", Sprite, "leaves:flag", "0", "", "not drawn close to the eye" },

    { "whole", "addTemplate", Bundle, "part:thing", "", "", "a part of the effect, or a sound; setPosition and setRotation after it are about that part" },
    { "whole", "setPosition", Bundle, "place:place", "0/0/0", "m", "where that part is" },
    { "whole", "setRotation", Bundle, "turn:place", "0/0/0", "degrees", "how it is turned" },
    { "whole", "timeToLive", Bundle, "seconds:span", "1", "s", "how long the effect lasts; -1: until it is stopped, when it hangs on something" },
    { "whole", "randomAgeFactor", Bundle, "part:span", "1", "", "how much faster or slower all of it may go, by chance" },
    { "whole", "speedFromPhysics", Bundle, "takes:flag", "0", "", "what it makes starts with the speed of what it hangs on" },
    { "whole", "addWorkOnMaterial", Bundle, "material:whole", "", "", "+it plays on this material of the ground alone: wheels, tracks, steps" },
    { "whole", "minDistanceUnderwaterSurface", Bundle, "metres:number", "-1", "m", "only so deep under water" },
    { "whole", "maxDistanceUnderwaterSurface", Bundle, "metres:number", "-1", "m", "and no deeper" },
    { "whole", "windType", Bundle, "kind:words", "", "", "it blows: a blast, a rotor" },
    { "whole", "windDirection", Bundle, "ahead:place", "0/0/0", "", "where to" },
    { "whole", "windSpeed", Bundle, "speed:number", "0", "m/s", "how hard" },
    { "whole", "windBlowTime", Bundle, "seconds:number", "0", "s", "how long" },
    { "whole", "windFalloff", Bundle, "fall:words", "0", "m", "how far ahead" },
    { "whole", "windRadialFalloff", Bundle, "metres:number", "0", "m", "how far aside" },
    { "whole", "windIsDynamic", Bundle, "moves:flag", "0", "", "it moves with the effect" },
    { "whole", "startAtCreation", Bundle, "at:flag", "0", "", "it plays as soon as it is there" },
    { "whole", "setStartOnEffects", Bundle, "bits:whole", "0", "", "what makes it begin, a bit each: 1 what it hangs on begins" },
    { "whole", "setStopOnEffects", Bundle, "bits:whole", "0", "", "what makes it end, a bit each: 1 what it hangs on ends" },

    { "light", "lightType", Light, "kind:one(Point,Spot,SpotProjector,Directional)", "Point", "", "all around, a cone, a cone with a picture, or like the sun" },
    { "light", "color", Light | Mark, "colour:colour", "1/1/1", "", "its colour" },
    { "light", "intensity", Light, "strength:number", "0.7", "", "how strong it is" },
    { "light", "attenuationRange1", Light, "metres:number(0,2000)", "4", "m", "full up to there" },
    { "light", "attenuationRange2", Light, "metres:number(0,2000)", "5", "m", "and gone there" },
    { "light", "coneAngle1", Light, "angle:number(0,180)", "22.5", "degrees", "full inside of that" },
    { "light", "coneAngle2", Light, "angle:number(0,180)", "22.5", "degrees", "and gone outside of that" },
    { "light", "projectorTexture", Light, "[picture:picture]", "", "", "the picture that a SpotProjector throws" },
    { "light", "projectorFov", Light, "angle:number", "1.0472", "", "how wide it throws it" },
    { "light", "projectorAspect", Light, "part:number", "1", "", "its width, of its height" },
    { "light", "projectorNear", Light, "metres:number", "0.001", "m", "from there" },
    { "light", "projectorFar", Light, "metres:number", "5", "m", "to there" },
    { "light", "fov", Light, "angle:number", "8", "", "of the cone" },
    { "light", "speccolor", Light, "colour:colour", "1/1/1", "", "of what shines in it" },
    { "light", "HDRIntensity", Light, "strength:number", "1", "", "for pictures with more than white" },
    { "light", "scale", Light, "size:place", "1/1/1", "", "its size" },
    { "light", "isDynamic", Light, "moves:flag", "0", "", "worked out in the game, not in the light maps" },
    { "light", "affectingType", Light, "what:whole(0,4)", "0", "", "1: it goes out by itself after two pictures" },
    { "light", "affectLightmappedObjects", Light, "also:flag", "1", "", "houses as well" },
    { "light", "castsStaticShadow", Light, "casts:flag", "0", "", "in the light maps" },
    { "light", "castsDynamicShadow", Light, "casts:flag", "0", "", "asked for in 2005, drawn by nobody yet" },
    { "light", "objectShadows", Light, "part:number", "1", "", "for the light maps" },
    { "light", "shadowIntensity", Light, "part:number", "0.85", "", "for the light maps" },
    { "light", "softness", Light, "part:number", "0", "", "for the light maps" },
    { "light", "selfLights", Light, "also:flag", "1", "", "for the light maps" },
    { "light", "selfShadows", Light, "also:flag", "0", "", "for the light maps" },
    { "light", "supportsPerVertex", Light, "also:flag", "1", "", "for cards of 2005" },
    { "light", "supportsPerPixel", Light, "also:flag", "0", "", "for cards of 2005" },
    { "light", "supportsGlow", Light, "also:flag", "1", "", "for cards of 2005" },
    { "light", "supportsEmitter", Light, "also:flag", "1", "", "for cards of 2005" },
    { "light", "flicker", Light, "part:number(0,1)", "0", "", "how much it flickers" },
    { "light", "enabled", Light, "on:flag", "1", "", "whether it shines" },

    { "look", "decalTextureName", Mark, "picture:picture", "", "", "its texture" },
    { "look", "size", Mark, "metres:number(0,50)", "1", "m", "how large it is" },
    { "look", "randomSize", Mark, "metres:number(0,50)", "0", "m", "up to so much larger" },
    { "look", "rotation", Mark, "angle:number", "0", "degrees", "how it is turned" },
    { "look", "randomRotation", Mark, "angle:number", "0", "degrees", "up to so much further" },
    { "look", "randomColorIntensity", Mark, "part:number", "0", "", "how much darker one may be than another" },
    { "look", "isStatic", Mark, "stays:flag", "0", "", "it is part of the level" },
    { "look", "animationEnable", Mark, "moves:flag", "0", "", "its texture is a sheet of pictures" },
    { "look", "animationSpeed", Mark, "speed:number", "1", "a second", "how many of them it shows" },
    { "look", "animationRandomizedStartFrame", Mark, "chance:flag", "0", "", "each one begins with another picture" },

    // Nothing that one sees: what the editor of 2005 and its people have left in the files.
    { "file", "createdInEditor", 0xFF, "by:words", "0", "", "" },
    { "file", "modifiedByUser", 0xFF, "who:words", "", "", "" },
    { "file", "creator", 0xFF, "who:words", "", "", "" },
    { "file", "saveInSeparateFile", 0xFF, "so:flag", "0", "", "" },
    { "file", "hasMobilePhysics", 0xFF, "so:flag", "0", "", "" },
    { "file", "floaterMod", 0xFF, "part:number", "0", "", "" },
    { "file", "preCacheObject", 0xFF, "so:words", "0", "", "" },
    { "file", "physicsType", 0xFF, "so:words", "", "", "" },
    { "file", "createNotInGrid", 0xFF, "so:flag", "0", "", "" },
    { "file", "geometry", Bundle | Mark | Light, "what:words", "", "", "" },
    { "file", "material", 0xFF, "what:words", "", "", "" },
    { "file", "collisionGroups", 0xFF, "what:words", "", "", "" },
    { "file", "createComponent", 0xFF, "what:words", "", "", "" },
};

// ---- what OpenBF2 adds. The game of 2005 says that it does not know the line and goes on.
const Row kOurs[] = {
    { "birth", "fx.burst", Sprite, "seconds:number(0,600) many:whole(1,4000)", "", "s", "+so many at once at that time, whatever emitFrequency says" },
    { "birth", "fx.perMetre", Sprite, "many:number(0,200)", "0", "a m", "so many for each metre that it moves, in place of emitFrequency: no gaps behind a fast vehicle" },
    { "birth", "fx.shape", Sprite, "shape:one(cone,ring,disc,line,camera) [size:number(0,500)] [width:number(0,500)]", "", "", "where they are born, in place of emitterType. cone: angle in degrees and radius; ring: radius and width; disc: radius; line: length; camera: a box of that size about the eye" },
    { "birth", "fx.fromGround", Sprite, "metres:number(0,200)", "0", "m", "they begin on the ground or the water under the source, as long as it is no higher than that: the dust that a gun raises, the wash of a rotor" },
    { "birth", "fx.fromRay", Sprite, "metres:number(0,2000)", "0", "m", "they begin where a line from the source along emitDirection meets something, no farther away than that; where nothing is, none begins: the dot of a laser, sparks where it cuts" },
    { "birth", "fx.decor", Sprite, "so:flag", "0", "", "it only decorates: the engine may make more or less of it, and the graphics card moves it where it can. Never what hides somebody" },
    { "birth", "fx.count", Sprite, "times:number(1,100)", "1", "", "#so many times as many of them, with fx.decor" },
    { "motion", "fx.rest", Sprite, "seconds:number(0,60)", "0", "s", "#so long one lies where it fell, with fx.decor and collisionEnable" },
    { "motion", "fx.turbulence", Sprite, "strength:number(0,200) [size:number(0.05,100)]", "0", "m/s2", "eddies: how hard they pull and how large they are" },
    { "motion", "fx.vortex", Sprite, "turns:number(-20,20) [radius:number(0.05,500)]", "0", "turns/s", "they go round the upright axis of the source, slower outside of that radius" },
    { "motion", "fx.hugGround", Sprite, "part:number(0,1)", "0", "", "they stay low and run along the ground: dust, gas" },
    { "motion", "fx.walls", Sprite, "metres:number(0,14)", "0", "m", "walls and ceilings stop them, as far as that from their source, and they are no larger than the room they are in" },
    { "look", "fx.curve", Sprite, "what:one(size,opacity) point:pair...", "", "", "a curve through up to nine points, time/value, in place of sizeGraph or transparencyGraph: time 0 is birth and 1 the end" },
    { "whole", "fx.mark", Bundle, "decal:thing [times:number(0.05,50)]", "", "", "when it begins it leaves this Decal on the ground or the wall under it, so many times as large: a crater, soot, a splash" },
    { "whole", "fx.hides", Bundle, "how:words", "1", "", "+with openbf2.effects.hide 1 it hides who is behind it from bots, and his name: 0: never; 1.5: so many times as much as its particles say; 12/3/4: a ball of 12 m, for three seconds, gone after four more" },
    { "whole", "fx.cloud", Bundle, "cubic:number(1,1500) [times:words] [heat:number(-1,1)]", "", "m3", "with openbf2.smoke.volume 1 it throws up so much dust, that fills the place it is in as smoke does, stops at walls and comes out of windows; 0.7/1.2/6: seconds until all of it is out, that it stays thick and until it is gone; heat: -1 it creeps along the ground, 1 it rises" },
    { "whole", "fx.cloudColor", Bundle, "colour:colour [ground:number(0,1)]", "0.76/0.68/0.56 0.35", "", "the colour of that dust, and how much of the colour of the ground there it takes on" },
    { "whole", "fx.scale", Bundle, "times:number(0.02,20)", "1", "", "all of it so many times as large, with the effects in it: its places and its sprites; they fly faster and live longer by the root of that" },
    { "look", "fx.beam", Sprite, "metres:number(0,2000) [width:number(0.001,50)]", "", "m", "one picture for as long as it plays, from the source along emitDirection to the first thing there, no longer than that: a laser, the light of a lamp in mist, a wire. The top of its texture is the far end" },
    { "look", "fx.solid", Sprite, "so:flag", "0", "", "#it hides what is behind it, like a stone or a clod: its edge is where the texture covers a third. With fx.decor" },
    { "look", "fx.stretch", Sprite, "seconds:number(0,1)", "0", "s", "as long as the way that it flies in this time: sparks, drops" },
    { "look", "fx.lit", Sprite, "part:number(0,1)", "0", "", "#how much of the light of the level it takes on" },
    { "look", "fx.softEdge", Sprite, "metres:number(0,20)", "0", "m", "#it thins out where it comes so near to the ground, a wall or anybody. No more than 0.3 m without fx.decor: what hides somebody hides them in every renderer" },
    { "look", "fx.reliefMap", Sprite, "sides:picture others:picture", "", "", "#what comes through of light from the right, the left and above, and from below, from the eye and from behind; as many pictures as its sheet has, each one whole" },
    { "look", "fx.glow", Sprite, "strength:number(0,20)", "0", "", "#how brightly the flames shine that the second relief map has in its fourth channel: fire within smoke" },
    { "look", "fx.haze", Sprite, "part:number(0,0.3)", "0", "", "#it is not seen and bends what is behind it, by so much of the height of the picture at 10 m: hot air, a blast. Red and green of its texture say where to, blue how much; its alpha is 0, for renderers that would show it" },
    { "look", "fx.motionMap", Sprite, "picture:picture [far:number(0,1)]", "", "", "#how its smoke moves from one picture of the sheet to the next, red across and green down; how far at most, of the width of a picture" },
    { "look", "fx.groundColor", Sprite, "part:number(0,1)", "0", "", "how much of the colour of the ground where it begins it takes on; color1 and color2 say how bright: 0.5 is as bright as that ground" },
    { "look", "fx.temperature", Sprite, "from:number(300,12000) to:number(300,12000)", "", "degrees", "the colour of something so hot, at birth and at the end, in place of color1 and color2" },
    { "chain", "fx.play", Weapon, "when:one(fire,hot) effect:effect [at:place]", "", "", "+an effect of the weapon itself: with each shot, or for as long as its barrel is hot; there in the space of the weapon, or where its muzzle effect is" },
    { "chain", "fx.heat", Weapon, "shots:whole(1,2000) [seconds:number(0.5,120)]", "25 8", "s", "after so many shots in a row the barrel is hot, and so long it takes to cool down" },
    { "chain", "fx.when", Sprite, "this:one(dry,wet,rain,snow,day,night,water,air)...", "", "", "+only then something is born: one of these has to be so, and with more lines each of them. wet: the ground, for a while after the rain as well; water, air: where the source is, or with fx.fromGround whether water lies under it" },
    { "chain", "fx.drive", Sprite, "what:one(count,size,opacity,speed,life) by:one(speed,height,wind,rain,wet,engine,heat,damage,ammo) from:number to:number least:number(0,20) most:number(0,20)", "", "", "+times `least` when that is `from` or less, times `most` when it is `to` or more: by the speed of the source in m/s, its height over the ground in metres, the wind in m/s, the rain or the wet of the ground from 0 to 1" },
    { "chain", "fx.trail", Mesh, "system:thing", "", "", "each piece leaves this SpriteParticleSystem behind it on its way, by its fx.perMetre: debris that smokes" },
    { "chain", "tracer.effect", Round, "effect:effect", "", "", "this effect flies with each tracer, beside its mesh, or alone when the round has no tracerTemplate: light, sparks, smoke. The z axis is the way it flies" },
    { "chain", "tracer.visibleFrom", Round | ItsTracer, "metres:number(0,2000)", "0", "m", "nearer to the muzzle than that nothing of the tracer is seen" },
    { "chain", "tracer.burn", Round | ItsTracer, "seconds:number(0,60)", "0", "s", "after that it goes out; 0: never" },
    { "look", "tracer.color", Round | ItsTracer, "colour:colour [bright:number(0.05,20)]", "", "", "the tracer is a line of light in this colour and no longer its mesh, for every round that names this tracerTemplate, or for this round alone: hot in the middle, with a halo, from the muzzle to where it strikes" },
    { "look", "tracer.width", Round | ItsTracer, "centimetres:number(0.1,200)", "7", "cm", "of a tracer with tracer.color: how thick what burns is, for a round with tracerSizeModifier 1. That line makes it thinner or thicker, and with it its glow and how far it lights. Far away it is never thinner than a point of the picture" },
    { "look", "tracer.length", Round | ItsTracer, "seconds:number(0.001,0.5)", "0.02", "s", "of a tracer with tracer.color: it is as long as the way that it flies in this time" },
    { "look", "tracer.halo", Round | ItsTracer, "times:number(1,60) [bright:number(0,4)]", "13 0.8", "", "of a tracer with tracer.color: how many times as wide as what burns, and how bright" },
    { "look", "tracer.glow", Round | ItsTracer, "strength:number(0,6) [size:number(0.2,4)]", "1 1", "", "of a tracer with tracer.color: its light spills over whatever is about it in the picture, as in an eye or a lens; how strongly, how far. Direct3D 11 and 12" },
    { "look", "tracer.light", Round | ItsTracer, "metres:number(0,40) [bright:number(0,20)]", "0 1", "m", "#of a tracer with tracer.color: it lights what it flies past, as far as this and as brightly: at night, and hardly by day. With openbf2.lamps.many" },
    { "look", "tracer.smoke", Round | ItsTracer, "seconds:number(0,10) [covers:number(0,1)] [metres:number(0.02,3)]", "0 0.4 0.35", "s", "of a tracer with tracer.color: a thread of smoke behind it, all the way from the muzzle, that hangs there so long, gets wide and thins out" },
    { "look", "tracer.flicker", Round | ItsTracer, "part:number(0,1)", "0.15", "", "of a tracer with tracer.color: how unsteady it burns" },
    { "look", "tracer.glance", Round | ItsTracer, "chance:number(0,1) [angle:number(0,90)] [speed:number(0.05,1)] [seconds:number(0.1,5)]", "0 20 0.4 0.9", "", "of a tracer with tracer.color: it glances off what it strikes flatter than that angle, with that chance and that part of its speed, falls and goes out" },
    { "chain", "tracer.ricochet", Round, "chance:number(0,1) effect:effect [angle:number(0,90)]", "", "", "a tracer that strikes flatter than that angle, 20 degrees, begins this effect there with that chance; its y axis is the way that it glances off" },
    { "chain", "fx.on", Sprite | Mesh, "when:one(birth,hit,death) effect:effect [chance:number(0,1)] [many:number(0,60)]", "", "", "+another effect begins there: when one is born, touches the ground or is gone; with that chance, and no more than so many a second" },
};

std::string lower(std::string word)
{
    for (std::string::iterator c = word.begin(); c != word.end(); ++c)
        *c = static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
    return word;
}

Wants kind(const std::string& word)
{
    static const struct { const char* word; Wants wants; } kKinds[] = {
        { "number", Wants::Number }, { "whole", Wants::Whole }, { "flag", Wants::Flag }, { "place", Wants::Place }, { "graph", Wants::Graph }, { "pair", Wants::Pair },
        { "spread", Wants::Spread }, { "span", Wants::Span }, { "colour", Wants::Colour }, { "picture", Wants::Picture }, { "effect", Wants::Effect }, { "thing", Wants::Thing }, { "sound", Wants::Sound } };
    for (const auto& one : kKinds)
        if (word == one.word)
            return one.wants;
    return Wants::Words;
}

Argument argument(std::string word)
{
    Argument out;
    if (word.size() > 1 && word[0] == '[')
    {
        out.optional = true;
        word = word.substr(1, word.size() - 2);
    }
    if (word.size() > 3 && word.compare(word.size() - 3, 3, "...") == 0)
    {
        out.more = true;
        word.resize(word.size() - 3);
    }
    const std::string::size_type colon = word.find(':'), open = word.find('(');
    out.name = word.substr(0, colon);
    const std::string of = word.substr(colon + 1, open == std::string::npos ? std::string::npos : open - colon - 1);
    std::vector<std::string> inside;
    if (open != std::string::npos)
    {
        std::stringstream in(word.substr(open + 1, word.size() - open - 2));
        for (std::string part; std::getline(in, part, ','); )
            inside.push_back(part);
    }
    if (of == "one")
    {
        out.wants = Wants::One;
        out.choices = inside;
        return out;
    }
    out.wants = kind(of);
    out.bounded = inside.size() == 2 && number(inside[0], out.least) && number(inside[1], out.most);
    return out;
}

std::vector<Line> read()
{
    std::vector<Line> all;
    const struct { const Row* rows; std::size_t count; bool ours; } kParts[] = { { kOurs, sizeof(kOurs) / sizeof(kOurs[0]), true }, { kOld, sizeof(kOld) / sizeof(kOld[0]), false } };
    for (const auto& part : kParts)
        for (std::size_t i = 0; i < part.count; ++i)
        {
            const Row& row = part.rows[i];
            Line one;
            one.name = row.name;
            one.of = row.of;
            one.group = row.group;
            one.first = row.first;
            one.unit = row.unit;
            one.ours = part.ours;
            one.about = row.about;
            if (one.about[0] == '+')
            {
                one.adds = true;
                one.about.erase(0, 1);
            }
            if (one.about[0] == '#')            // Direct3D 12 alone
            {
                one.drawnBy = Direct3D12;
                one.about.erase(0, 1);
            }
            one.adds = one.adds || one.name == "addTemplate";
            std::stringstream in(row.wants);
            for (std::string word; in >> word; )
                one.arguments.push_back(argument(word));
            all.push_back(one);
        }
    // Six numbers of an effect that go by what it hangs on, from four sources: EmitScaleFactorFromSpeed 2/5 is nothing below 2 m/s and all of it from 5.
    static const struct { const char* name; const char* about; } kDriven[] = {
        { "AlphaIntensity", "how much it covers" }, { "EmitScaleFactor", "how many are born" }, { "EmitSpeedScale", "how fast they start" }, { "AgeScaleFactor", "how fast all of it goes" },
        { "StartAge", "how old they are at birth" }, { "SoundIntensity", "how loud it is" } };
    static const struct { const char* name; const char* wants; const char* unit; const char* about; } kBy[] = {
        { "Range", "ends:pair", "", ", from and to" }, { "Used", "so:flag", "", " goes by what follows" }, { "FromSpeed", "ends:pair", "m/s", " by its speed" },
        { "FromSpeedInDof", "ends:pair", "m/s", " by its speed ahead" }, { "FromRotationalSpeed", "ends:pair", "", " by how fast it turns" }, { "FromAltitude", "ends:pair", "m", " by its height above the ground" } };
    for (const auto& what : kDriven)
        for (const auto& by : kBy)
        {
            Line one;
            one.name = std::string(what.name) + by.name;
            one.of = Bundle;
            one.group = "chain";
            one.unit = by.unit;
            one.about = std::string(what.about) + by.about;
            one.arguments.push_back(argument(by.wants));
            all.push_back(one);
        }
    return all;
}

std::size_t distance(const std::string& a, const std::string& b)
{
    std::vector<std::size_t> row(b.size() + 1);
    for (std::size_t j = 0; j < row.size(); ++j) row[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        std::size_t corner = row[0];
        row[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j)
        {
            const std::size_t up = row[j];
            row[j] = (std::min)((std::min)(row[j] + 1, row[j - 1] + 1), corner + (a[i - 1] == b[j - 1] ? 0u : 1u));
            corner = up;
        }
    }
    return row[b.size()];
}

} // anonymous namespace

std::string Line::form() const
{
    std::string out = name;
    for (const Argument& one : arguments)
        out += one.optional ? " [" + one.name + "]" : " " + one.name;
    if (!arguments.empty() && arguments.back().more)
        out += " ...";
    return out;
}

const std::vector<Line>& lines()
{
    static const std::vector<Line> all = read();
    return all;
}

const Line* line(const std::string& name, unsigned of)
{
    const std::string wanted = lower(name);
    for (const Line& one : lines())
        if ((one.of & of) && lower(one.name) == wanted)
            return &one;
    return 0;
}

unsigned kindOf(const std::string& className)
{
    static const struct { const char* name; unsigned of; } kClasses[] = {
        { "spriteparticlesystem", Sprite }, { "nonscreenalignedparticlesystem", Flat }, { "trailsystem", Trail }, { "meshparticlesystem", Mesh }, { "particlesystememitter", Sources },
        { "effectbundle", Bundle }, { "wheeleffectbundle", Bundle }, { "airdrafteffectbundle", Bundle }, { "lightsource", Light }, { "decal", Mark },
        { "genericfirearm", Weapon }, { "genericprojectile", Round }, { "particle", ItsTracer } };
    const std::string wanted = lower(className);
    for (const auto& one : kClasses)
        if (wanted == one.name)
            return one.of;
    return 0;
}

std::string nearest(const std::string& name)
{
    const std::string wanted = lower(name);
    std::string best;
    std::size_t least = wanted.size() / 3 + 1;
    for (const Line& one : lines())
    {
        const std::size_t far = distance(wanted, lower(one.name));
        if (far < least)
        {
            least = far;
            best = one.name;
        }
    }
    return best;
}

bool number(const std::string& word, double& out)
{
    std::istringstream in(word);
    in.imbue(std::locale::classic());
    double value = 0.0;
    if (!(in >> value) || !std::isfinite(value))
        return false;
    in >> std::ws;
    if (!in.eof())
        return false;
    out = value;
    return true;
}

bool numbers(const std::string& word, std::vector<double>& out)
{
    out.clear();
    std::stringstream in(word);
    for (std::string part; std::getline(in, part, '/'); )
    {
        double value = 0.0;
        if (!number(part, value))
            return false;
        out.push_back(value);
    }
    return !out.empty() && word[word.size() - 1] != '/';
}

bool fits(const Line& line, const std::vector<std::string>& words, std::string& complaint)
{
    const std::vector<Argument>& wanted = line.arguments;
    std::size_t least = 0, group = 0;               // what has to be there; whether the last one may come again
    for (const Argument& one : wanted)
        least += one.optional ? 0u : 1u;
    if (!wanted.empty() && wanted.back().more)
        group = 1;
    if (words.size() < least)
    {
        complaint = "it wants " + line.form();
        return false;
    }
    if (words.size() > wanted.size() && group == 0)
    {
        complaint = "more words than " + line.form();
        return false;
    }
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        const Argument& one = i < wanted.size() ? wanted[i] : wanted.back();
        const std::string& word = words[i];
        double value = 0.0;
        std::vector<double> several;
        bool good = !word.empty();
        std::string what;
        switch (one.wants)
        {
        case Wants::Number: good = number(word, value); what = "a number"; break;
        case Wants::Whole:  good = number(word, value) && value == std::floor(value); what = "a whole number"; break;
        case Wants::Flag:   good = number(word, value) && (value == 0.0 || value == 1.0); what = "0 or 1"; break;
        case Wants::Place:
        case Wants::Colour: good = numbers(word, several) && several.size() == 3; what = "three numbers, as 1/2/3"; break;
        case Wants::Graph:  good = numbers(word, several) && several.size() == 4; what = "four numbers, as 0/0/1/0"; break;
        case Wants::Pair:   good = numbers(word, several) && several.size() == 2; what = "two numbers, as 0/1"; break;
        case Wants::Spread: good = lower(word).compare(0, 4, "crd_") == 0; what = "a spread, as CRD_UNIFORM/0/1/0"; break;
        case Wants::Span:   good = number(word, value) || lower(word).compare(0, 4, "crd_") == 0; what = "a number, or a spread as CRD_NONE/8/0/0"; break;
        case Wants::One:
            good = false;
            for (const std::string& choice : one.choices)
            {
                good = good || lower(choice) == lower(word);
                what += (what.empty() ? "" : ", ") + choice;
            }
            what = "one of " + what;
            break;
        default: what = "a name"; break;
        }
        if (!good)
        {
            complaint = one.name + " is " + what + ", not " + (word.empty() ? "nothing" : word);
            return false;
        }
        if (one.bounded && (value < one.least || value > one.most))
        {
            std::ostringstream text;
            text.imbue(std::locale::classic());
            text << one.name << " goes from " << one.least << " to " << one.most << ", not " << word;
            complaint = text.str();
            return false;
        }
    }
    return true;
}

} // namespace effects
} // namespace hfe
} // namespace dice

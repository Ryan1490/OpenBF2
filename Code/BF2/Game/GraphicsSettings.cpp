// [CHOSEN, not recovered] See GraphicsSettings.h and docs/graphics-settings.md.

#include "GraphicsSettings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace graphics {

namespace {

const char kFirstWords[] = "OpenBF2 graphics";
const int  kFormat = 1;                     // raise it when a line of the file changes its meaning

// A new setting is one line here, a value for each preset included, and one line in each file of
// Menu/Modern/pages/texts. `values` goes from the lightest to the heaviest.
const Setting kSettings[] =
{
//    name                    group       place            target                              values                               presets                               when       cpu gpu mem grows
    // Tab "display".
    { "screen.mode",            "screen",   OwnValue,        "",                                 "window borderless fullscreen",      "-",                                  AtMenu,     0, 0, 0, false },
    { "screen.format",          "screen",   OwnValue,        "",                                 "native 4:3 16:10 16:9 21:9 32:9 all", "-",                                AtOnce,     0, 0, 0, false },
    { "video.resolution",       "screen",   VideoRecord,     "resolution",                       "",                                  "-",                                  AtMenu,     0, 3, 2, false },

    { "screen.frameLimit",      "rate",     OwnValue,        "",                                 "0 screen 30 60 75 90 100 120 144 165 200 240", "-",                       AtOnce,     0, 0, 0, false },
    { "screen.wantedRate",      "rate",     OwnValue,        "",                                 "0 60 120 144 165",                  "-",                                  AtOnce,     0, 0, 0, false },

    // One choice for all profiles of the machine, read before there is a window; shown where the engine has a second renderer.
    { "screen.renderer",        "renderer", OwnValue,        "",                                 "d3d9 dx12",                         "-",                                  AtStart,    0, 0, 0, false },

    // Tab "graphics".
    { "video.antialiasing",     "edges",    VideoRecord,     "antialiasing",                     "",                                  "- Off 2Samples 4Samples 8Samples",   AtMenu,     0, 2, 2, false },
    { "image.softCutouts",      "edges",    ConsoleProperty, "openbf2.image.softCutouts",        "0 1",                               "0 0 1 1 1",                          AtOnce,     0, 1, 0, false },
    { "image.detailFade",       "edges",    ConsoleProperty, "openbf2.image.detailFade",         "0 0.25 0.5",                        "0 0 0.25 0.25 0.25",                 AtOnce,     1, 1, 0, false },
    { "video.textures",         "edges",    VideoRecord,     "textures",                         "1 2 3",                             "3 1 2 3 3",                          NextLevel,  0, 1, 3, false },
    { "video.filtering",        "edges",    VideoRecord,     "filtering",                        "1 2 3",                             "3 1 2 3 3",                          NextLevel,  0, 1, 0, false },
    { "image.textureMips",      "edges",    ConsoleProperty, "openbf2.image.textureMips",        "0 1",                               "0 1 1 1 1",                          NextLevel,  0, 0, 1, false },

    { "video.viewDistance",     "distance", VideoRecord,     "viewDistance",                     "0.5 0.6 0.75 0.9 1",                "1 0.75 0.9 1 1",                     AtOnce,     3, 2, 0, false },
    { "image.detailDistance",   "distance", ConsoleProperty, "openbf2.image.detailDistance",     "0.5 0.75 1 1.25 1.5 2",             "1 0.75 1 1.25 1.5",                  AtOnce,     2, 2, 0, true  },
    { "video.geometry",         "distance", VideoRecord,     "geometry",                         "1 2 3",                             "3 2 2 3 3",                          NextLevel,  2, 2, 0, false },
    { "video.terrain",          "distance", VideoRecord,     "terrain",                          "1 2 3",                             "3 1 2 3 3",                          NextLevel,  1, 2, 0, false },

    { "shadows.level",          "shadows",  ConsoleProperty, "openbf2.sunShadows.enabled",       "0 1",                               "0 1 1 1 1",                          AtOnce,     2, 2, 2, false },
    { "shadows.size",           "shadows",  ConsoleProperty, "openbf2.sunShadows.size",          "1024 2048 4096 8192",               "1024 1024 2048 4096 8192",           AtOnce,     0, 2, 3, false },
    { "shadows.farRange",       "shadows",  ConsoleProperty, "openbf2.sunShadows.farRange",      "100 150 200 300 400 600 800 1000",  "100 100 200 300 600",                AtOnce,     2, 2, 0, true  },
    { "shadows.farInterval",    "shadows",  ConsoleProperty, "openbf2.sunShadows.farInterval",   "6 5 4 3 2 1",                       "4 4 3 3 2",                          AtOnce,     2, 1, 0, true  },
    { "shadows.nearRange",      "shadows",  ConsoleProperty, "openbf2.sunShadows.nearRange",     "40 60 80 100 150 200",              "40 60 60 80 100",                    AtOnce,     1, 1, 0, false },
    { "shadows.soldierRange",   "shadows",  ConsoleProperty, "openbf2.sunShadows.soldierRange",  "40 60 80 100 150 200",              "40 40 80 100 150",                   AtOnce,     1, 1, 0, false },
    // Hidden until the engine has them, and off by default; no preset has been measured with them.
    { "shadows.contact",        "shadows",  ConsoleProperty, "openbf2.contactShadows.enabled",   "0 1",                               "-",                                  AtOnce,     0, 1, 0, false },
    { "video.shadows",          "shadows",  VideoRecord,     "shadows",                          "0 3",                               "3 3 3 3 3",                          NextLevel,  1, 1, 0, false },

    { "video.lighting",         "light",    VideoRecord,     "lighting",                         "1 2 3",                             "3 2 2 3 3",                          NextLevel,  0, 2, 0, false },
    { "video.lights",           "light",    VideoRecord,     "lights",                           "0 1 2 3",                           "3 1 2 3 3",                          NextLevel,  2, 1, 0, false },
    { "video.effects",          "light",    VideoRecord,     "effects",                          "1 2 3",                             "3 1 2 3 3",                          NextLevel,  1, 2, 0, false },
    { "image.fineColors",       "light",    ConsoleProperty, "openbf2.image.fineColors",         "0 1",                               "0 0 0 0 1",                          AtOnce,     0, 1, 3, false },
    { "light.sunRays",          "light",    ConsoleProperty, "openbf2.sunRays.enabled",          "0 1",                               "-",                                  AtOnce,     0, 1, 0, false },
    // Direct3D 12 and a mod that has them (docs/lamps.md)
    { "light.lamps",            "light",    ConsoleProperty, "openbf2.lamps.enabled",            "0 1",                               "1 0 1 1 1",                          AtOnce,     0, 2, 1, false },
    { "light.bounce",           "light",    ConsoleProperty, "openbf2.lamps.round",              "0 1",                               "1 0 0 1 1",                          AtOnce,     0, 2, 1, false },

    { "weather.clouds",         "weather",  ConsoleProperty, "openbf2.weatherLook.clouds",       "0 1 2 3",                           "2 0 1 2 3",                          AtOnce,     0, 2, 1, false },
    { "weather.cloudShade",     "weather",  ConsoleProperty, "openbf2.weatherLook.cloudShade",   "0 1",                               "1 0 1 1 1",                          AtOnce,     0, 1, 0, false },
    { "weather.fog",            "weather",  ConsoleProperty, "openbf2.weatherLook.fog",          "1 2 3 4",                           "4 1 2 4 4",                          AtOnce,     0, 2, 1, false },
    { "weather.ground",         "weather",  ConsoleProperty, "openbf2.weatherLook.ground",       "1 2 3 4",                           "3 1 2 3 4",                          AtOnce,     0, 2, 0, false },
    { "weather.surfaces",       "weather",  ConsoleProperty, "openbf2.weatherLook.surfaces",     "0 1",                               "1 1 1 1 1",                          AtOnce,     0, 2, 0, false },
    { "weather.tracks",         "weather",  ConsoleProperty, "openbf2.weatherLook.tracks",       "0 1 2 3",                           "2 0 1 2 3",                          AtOnce,     1, 1, 2, false },
    { "weather.drops",          "weather",  ConsoleProperty, "openbf2.weatherLook.drops",        "0.25 0.5 0.75 1",                   "1 0.5 1 1 1",                        AtOnce,     0, 1, 0, false },

    // Tab "sound", below the volumes of the profile (Menu/Modern/ModernMenuPlayer.cpp): shown where the engine has these properties.
    { "sound.spotted",          "volume",   ConsoleProperty, "openbf2.audio.spottedVolume",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "sound.spottedRepeat",    "volume",   ConsoleProperty, "openbf2.audio.spottedRepeat",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "sound.camera",           "volume",   ConsoleProperty, "openbf2.audio.cameraVolume",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "sound.wait",             "volume",   ConsoleProperty, "openbf2.audio.waitVolume",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "sound.deploy",           "volume",   ConsoleProperty, "openbf2.audio.deployVolume",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },

    // Tab "maps".
    { "image.loadingPictures",  "pictures", ConsoleProperty, "openbf2.maps.loadingPictures",     "0 1",                               "1 0 1 1 1",                          AtOnce,     0, 0, 1, false },

    { "page.autoEnter",         "entering", OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "page.quietEnd",          "entering", OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },

    { "card.people",            "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.poles",             "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.names",             "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.reach",             "card",     OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.air",               "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.feed",              "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.ways",              "card",     OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.vehicles",          "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.light",             "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.later",             "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.assets",            "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.guns",              "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.delays",            "card",     OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.hatching",          "card",     OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.grid",              "card",     OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "card.inset",             "card",     OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },

    // What the map of the commander shows: 0 never, 1 always, 2 from close by. The first one is what it is without a choice.
    { "chief.names",           "chief",    OwnValue,        "",                                 "1 2 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.stock",           "chief",    OwnValue,        "",                                 "0 2 1",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.orders",          "chief",    OwnValue,        "",                                 "1 2 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.ways",            "chief",    OwnValue,        "",                                 "1 2 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.soldiers",        "chief",    OwnValue,        "",                                 "2 1 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.rides",           "chief",    OwnValue,        "",                                 "2 1 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.guns",            "chief",    OwnValue,        "",                                 "2 1 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.enemies",         "chief",    OwnValue,        "",                                 "1 2 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.cross",           "chief",    OwnValue,        "",                                 "2 1 0",                            "-",                                  AtOnce,     0, 0, 0, false },
    { "chief.reach",           "chief",    OwnValue,        "",                                 "0 2 1",                            "-",                                  AtOnce,     0, 0, 0, false },

    // Tab "hud".
    { "screen.fitHud",          "hud",      ConsoleProperty, "openbf2.hud.fitScreen",            "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.motion",             "hud",      OwnValue,        "",                                 "full less none",                    "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.size",               "hud",      OwnValue,        "",                                 "1 0.75 0.85 1.15 1.3 1.5",         "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.opacity",            "hud",      OwnValue,        "",                                 "1 0.85 0.7 0.55 0.4",              "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.colours",            "hud",      OwnValue,        "",                                 "usual deutan tritan",              "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.key.hide",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.key.mark",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.key.page",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.key.turn",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.next",        "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.1",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.2",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.3",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.4",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.5",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.6",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.7",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.8",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "vision.key.9",           "hud",      OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.relief",             "hud",      OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "screens.live",           "hud",      OwnValue,        "",                                 "auto full half still",              "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.volume",             "hud",      OwnValue,        "",                                 "1 0.75 0.5 0.25 0",                 "-",                                  AtOnce,     0, 0, 0, false },
    { "hud.zone",               "hud",      ConsoleProperty, "openbf2.hud.zone",                 "0 2.3333 1.7778 1.3333",            "-",                                  AtOnce,     0, 0, 0, false },

    // docs/controls.md: of the mod's own field of view, and how the free camera of the dead flies.
    { "view.soldier",           "view",     ConsoleProperty, "openbf2.view.soldier",           "0.6 0.65 0.7 0.75 0.8 0.85 0.9 0.95 1", "-", AtOnce, 0, 0, 0, false },
    { "view.land",              "view",     ConsoleProperty, "openbf2.view.land",              "0.6 0.65 0.7 0.75 0.8 0.85 0.9 0.95 1", "-", AtOnce, 0, 0, 0, false },
    { "view.sea",               "view",     ConsoleProperty, "openbf2.view.sea",               "0.6 0.65 0.7 0.75 0.8 0.85 0.9 0.95 1", "-", AtOnce, 0, 0, 0, false },
    { "view.plane",             "view",     ConsoleProperty, "openbf2.view.plane",             "0.6 0.65 0.7 0.75 0.8 0.85 0.9 0.95 1", "-", AtOnce, 0, 0, 0, false },
    { "view.helicopter",        "view",     ConsoleProperty, "openbf2.view.helicopter",        "0.6 0.65 0.7 0.75 0.8 0.85 0.9 0.95 1", "-", AtOnce, 0, 0, 0, false },
    { "free.view",              "free",     ConsoleProperty, "openbf2.view.free",              "0.6 0.65 0.7 0.75 0.8 0.85 0.9 0.95 1", "-", AtOnce, 0, 0, 0, false },
    { "free.pace",              "free",     ConsoleProperty, "openbf2.view.freePace",          "0.1 0.25 0.5 0.75 1 1.5 2 3 5", "-", AtOnce, 0, 0, 0, false },
    { "free.look",              "free",     ConsoleProperty, "openbf2.view.freeLook",          "0.25 0.5 0.75 1 1.25 1.5 2 3", "-", AtOnce, 0, 0, 0, false },

    { "pointer.perFrame",       "pointer",  ConsoleProperty, "openbf2.hud.pointer.perFrame",     "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "pointer.speed",          "pointer",  ConsoleProperty, "openbf2.hud.pointer.speed",        "0.5 0.75 1 1.25 1.5 2 3",           "-",                                  AtOnce,     0, 0, 0, false },

    // Tab "controls".
    { "mouse.raw",              "mouse",    ConsoleProperty, "openbf2.controls.rawMouse",        "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "keyboard.windowsKey",    "keyboard", ConsoleProperty, "openbf2.controls.windowsKey",      "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },

    { "feet.holdToAim",         "feet",     ConsoleProperty, "openbf2.controls.holdToAim",       "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "feet.aimSpeed",          "feet",     ConsoleProperty, "openbf2.controls.aimSpeed",        "0.2 0.3 0.4 0.5 0.6 0.7 0.8 0.9 1 1.1 1.25 1.5 2","-",                                  AtOnce,     0, 0, 0, false },
    { "feet.parachuteOnJump",   "feet",     ConsoleProperty, "openbf2.controls.parachuteOnJump", "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "feet.crouchToggle",      "feet",     ConsoleProperty, "openbf2.controls.crouchToggle",    "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "feet.sprintToggle",      "feet",     ConsoleProperty, "openbf2.controls.sprintToggle",    "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },

    // Tab "menu": OpenBF2's own pages (Menu/Modern). The first value is the default; a style or a colour has any value.
    { "style.name",             "style",    OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "style.width",            "style",    OwnValue,        "",                                 "wide game narrow",                  "-",                                  AtOnce,     0, 0, 0, false },
    { "style.text",             "style",    OwnValue,        "",                                 "normal small large larger",         "-",                                  AtOnce,     0, 0, 0, false },
    { "style.panel",            "style",    OwnValue,        "",                                 "normal clear solid",                "-",                                  AtOnce,     0, 0, 0, false },
    { "style.blur",             "style",    OwnValue,        "",                                 "normal light none",                 "-",                                  AtOnce,     0, 0, 0, false },
    { "style.change",           "style",    OwnValue,        "",                                 "style fade slide zoom none",        "-",                                  AtOnce,     0, 0, 0, false },
    { "style.still",            "style",    OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },

    { "colour.palette",         "colours",  OwnValue,        "",                                 "style deutan tritan",               "-",                                  AtOnce,     0, 0, 0, false },
    { "colour.accent",          "colours",  OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "colour.panel",           "colours",  OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "colour.text",            "colours",  OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "colour.side1",           "colours",  OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "colour.side2",           "colours",  OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "colour.warn",            "colours",  OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },

    { "page.key",               "page",     OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "page.language",          "page",     OwnValue,        "",                                 "game english french",               "-",                                  AtOnce,     0, 0, 0, false },
    { "page.menu",              "page",     OwnValue,        "",                                 "modern original",                   "-",                                  AtOnce,     0, 0, 0, false },
    // docs/kits.md
    { "page.spawn",             "spawn",    OwnValue,        "",                                 "modern original",                   "-",                                  AtOnce,     0, 0, 0, false },
    { "spawn.enters",           "spawn",    OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "spawn.view",             "spawn",    OwnValue,        "",                                 "1 0",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "spawn.auto",             "spawn",    OwnValue,        "",                                 "0 1",                               "-",                                  AtOnce,     0, 0, 0, false },
    { "arsenal.back",            "spawn",    OwnValue,        "",                                 "soft clear dark",                    "-",                                  AtOnce,     0, 0, 0, false },
    { "page.arrange",           "places",   OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "arrange.spawn",          "places",   OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "arrange.squad",          "places",   OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "arrange.arsenal",         "places",   OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    // docs/squads.md
    { "field.level",            "field",    OwnValue,        "",                                 "normal full discreet",              "-",                                  AtOnce,     0, 0, 0, false },
    { "field.squad",            "field",    OwnValue,        "",                                 "usual never needed always",         "-",                                  AtOnce,     0, 0, 0, false },
    { "field.key",              "field",    OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "field.wheel",             "field",    OwnValue,        "",                                 "modern original",                    "-",                                  AtOnce,     0, 0, 0, false },
    { "field.radio",             "field",    OwnValue,        "",                                 "usual never needed always",          "-",                                  AtOnce,     0, 0, 0, false },
    { "radio.yes",               "field",    OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "radio.no",                "field",    OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "radio.next",              "field",    OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "radio.line",              "field",    OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.page",            "places",   OwnValue,        "",                                 "modern original",                    "-",                                  AtOnce,     0, 0, 0, false },
    // docs/commander.md: the keys of his page
    { "command.key.attack",     "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.spot",       "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.defend",     "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.go",         "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.destroy",    "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.repair",     "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.regroup",    "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.hold",       "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.all",        "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.eyes",       "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.live",       "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.artillery",  "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.drone",      "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.scan",       "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.crate",      "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.vehicle",    "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "command.key.jam",        "command",  OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    // docs/cameras.md
    { "camera.look",             "field",    OwnValue,        "",                                 "full low none",                      "-",                                  AtOnce,     0, 0, 0, false },
    { "camera.filter",           "places",   OwnValue,        "",                                 "day night false",                    "-",                                  AtOnce,     0, 0, 0, false },
    // Tab "game": what is felt. docs/camera-shake.md
    { "view.shake",             "feel",     ConsoleProperty, "openbf2.view.shake",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "view.blur",              "feel",     ConsoleProperty, "openbf2.view.blur",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "view.ringing",           "feel",     ConsoleProperty, "openbf2.view.ringing",
      "0 5 10 15 20 25 30 35 40 45 50 55 60 65 70 75 80 85 90 95 100", "-", AtOnce, 0, 0, 0, false },
    { "view.death",             "feel",     ConsoleProperty, "openbf2.view.death",               "2 1 0",                             "-",                                  AtOnce,     0, 0, 0, false },
    // docs/combat.md
    { "field.hits",              "combat",   OwnValue,        "",                                 "total each never",                   "-",                                  AtOnce,     0, 0, 0, false },
    { "field.hitHead",           "combat",   OwnValue,        "",                                 "1 0",                                "-",                                  AtOnce,     0, 0, 0, false },
    { "field.hurt",              "combat",   OwnValue,        "",                                 "full bar never",                     "-",                                  AtOnce,     0, 0, 0, false },
    { "field.killer",            "combat",   OwnValue,        "",                                 "key auto never",                     "-",                                  AtOnce,     0, 0, 0, false },
    { "field.killerKey",         "combat",   OwnValue,        "",                                 "",                                   "-",                                  AtOnce,     0, 0, 0, false },
    { "hit.sound",               "hits",     OwnValue,        "",                                 "each head never",                    "-",                                  AtOnce,     0, 0, 0, false },
    { "music.pages",             "music",    OwnValue,        "",                                 "normal never low high",              "-",                                  AtOnce,     0, 0, 0, false },

    { "screen.sizeBefore",      "hidden",   OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "keys.near",              "hidden",   OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
    { "last.match",             "hidden",   OwnValue,        "",                                 "",                                  "-",                                  AtOnce,     0, 0, 0, false },
};
const int kSettingCount = sizeof(kSettings) / sizeof(kSettings[0]);

const char* const kPresetNames[PresetCount] =
{
    "None", "Automatic", "Origin", "Low", "Medium", "High", "Ultra", "Custom"
};

std::map<int, std::vector<std::string> > s_presetsOfMod;
std::map<int, std::string> s_startsOfMod;

bool sameWord(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

bool asNumber(const std::string& text, double& number)
{
    if (text.empty())
        return false;
    char* end = 0;
    number = std::strtod(text.c_str(), &end);
    return *end == 0 && std::isfinite(number);
}

// The place of `value` in the list; between two places, the lighter one. -1 when it is lighter than the first,
// or no number.
int placeOf(const std::vector<std::string>& places, const std::string& value)
{
    double wanted = 0.0, first = 0.0, last = 0.0;
    for (std::size_t i = 0; i < places.size(); ++i)
        if (sameValue(places[i], value))
            return static_cast<int>(i);
    if (places.empty() || !asNumber(value, wanted) || !asNumber(places.front(), first) || !asNumber(places.back(), last))
        return -1;
    const bool rising = last >= first;
    int place = -1;
    for (std::size_t i = 0; i < places.size(); ++i)
    {
        double here = 0.0;
        if (asNumber(places[i], here) && (rising ? here <= wanted : here >= wanted))
            place = static_cast<int>(i);
    }
    return place;
}

} // anonymous namespace

std::string sizeForWindow(const std::vector<std::string>& modes, int roomWide, int roomHigh, int screenWide, int screenHigh)
{
    std::string best;
    double most = 0.0;
    for (const std::string& mode : modes)
    {
        int wide = 0, high = 0, rate = 0;
        if (std::sscanf(mode.c_str(), "%dx%d@%d", &wide, &high, &rate) < 2 || wide > roomWide || high > roomHigh || wide < 1 || high < 1)
            continue;
        const bool shape = screenHigh > 0 && std::fabs(static_cast<double>(wide) / high - static_cast<double>(screenWide) / screenHigh) < 0.08;
        const double worth = (shape ? 1.0e9 : 0.0) + static_cast<double>(wide) * high + rate / 1000.0;
        if (worth <= most)
            continue;
        most = worth;
        best = mode;
    }
    return best;
}

const char* presetName(Preset preset)
{
    return preset >= 0 && preset < PresetCount ? kPresetNames[preset] : kPresetNames[NoPreset];
}

Preset presetNamed(const std::string& name)
{
    for (int i = Automatic; i < PresetCount; ++i)
        if (sameWord(name, kPresetNames[i]))
            return static_cast<Preset>(i);
    return NoPreset;
}

int settingCount()
{
    return kSettingCount;
}

const Setting& setting(int index)
{
    return kSettings[index];
}

int settingNamed(const std::string& name)
{
    // The pages and the HUD ask with every picture, a dozen times each: a walk through the table, with a string made of each name in it, was 0.1 ms of all of them.
    const auto lowered = [](std::string word) {
        for (char& letter : word)
            letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
        return word;
    };
    static const std::map<std::string, int> s_all = [&] {
        std::map<std::string, int> all;
        for (int i = 0; i < kSettingCount; ++i)
            all.emplace(lowered(kSettings[i].name), i);
        return all;
    }();
    const std::map<std::string, int>::const_iterator found = s_all.find(lowered(name));
    return found != s_all.end() ? found->second : -1;
}

std::vector<std::string> words(const std::string& text)
{
    std::vector<std::string> result;
    std::string word;
    for (std::size_t i = 0; i <= text.size(); ++i)
    {
        if (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])))
        {
            word += text[i];
            continue;
        }
        if (!word.empty())
            result.push_back(word);
        word.clear();
    }
    return result;
}

bool sameValue(const std::string& a, const std::string& b)
{
    double left = 0.0, right = 0.0;
    if (asNumber(a, left) && asNumber(b, right))
        return std::fabs(left - right) <= 1.0e-4 * std::max(1.0, std::max(std::fabs(left), std::fabs(right)));
    return sameWord(a, b);
}

bool ofPicture(const Setting& setting)
{
    for (const char* group : { "screen", "rate", "edges", "distance", "shadows", "light", "weather", "pictures" })
        if (std::strcmp(setting.group, group) == 0)
            return true;
    return false;
}

// A card that cannot do one of them gets one before it. One after it was asked for on the command line.
static int placeOfRenderer(const std::string& name) { return name == "dx12" ? 2 : name == "dx11" ? 1 : 0; }

RendererState rendererState(const std::string& wanted, const std::string& atStart, const std::string& inUse)
{
    if (wanted != atStart)
        return RendererAtNextStart;
    return inUse.empty() || placeOfRenderer(inUse) >= placeOfRenderer(wanted) ? RendererAsWanted : RendererFellBack;
}

bool validValue(const Setting& setting, const std::string& value)
{
    if (value.empty() || value.size() > 64)
        return false;
    for (std::size_t i = 0; i < value.size(); ++i)
        if (!std::isalnum(static_cast<unsigned char>(value[i])) && !std::strchr("@._+-:", value[i]))
            return false;
    const std::vector<std::string> places = words(setting.values);
    if (places.empty())                             // the renderer's list, or a key: checked where it is used
        return true;
    for (std::size_t i = 0; i < places.size(); ++i)
        if (sameValue(places[i], value))
            return true;
    double number = 0.0, low = 0.0, high = 0.0;
    if (!asNumber(value, number) || !asNumber(places.front(), low) || !asNumber(places.back(), high))
        return false;
    if (low > high)
        std::swap(low, high);
    if (places.size() == 2)                         // a switch
        return false;
    return number >= low - 1.0e-4 && number <= high + 1.0e-4;
}

std::string screenFormat(int width, int height)
{
    if (width <= 0 || height <= 0)
        return std::string();
    const double ratio = static_cast<double>(width) / height;
    return ratio < 1.45 ? "4:3" : ratio < 1.69 ? "16:10" : ratio < 2.0 ? "16:9" : ratio < 2.9 ? "21:9" : "32:9";
}

std::string presetValue(const Setting& setting, Preset preset)
{
    if (preset < Origin || preset > Ultra)
        return std::string();
    const std::ptrdiff_t index = &setting - kSettings;
    const std::map<int, std::vector<std::string> >::const_iterator own = index >= 0 && index < kSettingCount ? s_presetsOfMod.find(static_cast<int>(index)) : s_presetsOfMod.end();
    const std::vector<std::string> values = own != s_presetsOfMod.end() ? own->second : words(setting.presets);
    const std::size_t column = static_cast<std::size_t>(preset - Origin);
    return column < values.size() && values[column] != "-" ? values[column] : std::string();
}

std::string startValue(int setting)
{
    const std::map<int, std::string>::const_iterator own = s_startsOfMod.find(setting);
    return own != s_startsOfMod.end() ? own->second : *kSettings[setting].values ? words(kSettings[setting].values).front() : std::string();
}

void forgetMod()
{
    s_presetsOfMod.clear();
    s_startsOfMod.clear();
}

static std::string notThere(const std::string& name)
{
    std::string near;
    const std::string group = name.substr(0, name.find('.') + 1);       // "weather.cloud": all of the weather
    for (int i = 0; !group.empty() && i < kSettingCount; ++i)
        if (std::strcmp(kSettings[i].group, "hidden") != 0 && std::string(kSettings[i].name).compare(0, group.size(), group) == 0)
            near += (near.empty() ? "" : ", ") + std::string(kSettings[i].name);
    return "there is no option " + name + (near.empty() ? std::string("; docs/graphics-settings.md has them") : "; there are " + near);
}

std::string startOfMod(const std::string& name, const std::string& value)
{
    const int index = settingNamed(name);
    if (index < 0 || std::strcmp(kSettings[index].group, "hidden") == 0)
        return notThere(name);
    const Setting& one = kSettings[index];
    if (one.place == ConsoleProperty)
        return name + std::string(" has a line of its own: ") + one.target;
    if (one.place == VideoRecord)
        return name + std::string(" is in the Video.con of each player");
    if (one.when == AtStart || std::strcmp(one.name, "screen.mode") == 0)
        return name + std::string(" is needed before there is a mod");
    if (!validValue(one, value))
        return value + " is none of its values: " + one.values;
    s_startsOfMod[index] = value;
    return std::string();
}

std::string presetsOfMod(const std::string& name, const std::vector<std::string>& values)
{
    const int index = settingNamed(name);
    if (index < 0 || std::strcmp(kSettings[index].group, "hidden") == 0)
        return notThere(name);
    const Setting& one = kSettings[index];
    if (one.place == OwnValue || !ofPicture(one))
        return name + std::string(" is not of the picture: no preset has it");
    if (values.size() != 5 && !(values.size() == 1 && values[0] == "-"))
        return std::string("one value each for Origin, Low, Medium, High and Ultra is needed, or - alone");
    for (const std::string& value : values)
        if (value != "-" && !validValue(one, value))
            return value + " is none of its values: " + one.values;
    if (values.size() == 5 && std::count(values.begin(), values.end(), std::string("-")) != 0)
        return std::string("- stands alone: a setting is in all presets or in none");
    s_presetsOfMod[index] = values;
    return std::string();
}

std::string lightened(const Setting& setting, const std::string& value, int steps)
{
    if (steps <= 0)
        return value;
    const std::vector<std::string> places = words(setting.values);
    const int place = placeOf(places, value);
    if (place <= 0)                                 // at the light end already, or not in the list
        return value;
    return places[static_cast<std::size_t>(std::max(0, place - steps))];
}

std::string lighter(const Setting& setting, const std::string& a, const std::string& b)
{
    const std::vector<std::string> places = words(setting.values);
    double left = 0.0, right = 0.0, first = 0.0, last = 0.0;
    if (places.empty() || !asNumber(a, left) || !asNumber(b, right) || !asNumber(places.front(), first)
        || !asNumber(places.back(), last))
        return placeOf(places, b) < placeOf(places, a) ? b : a;
    return (last >= first ? right < left : right > left) ? b : a;
}

// ---- choices -------------------------------------------------------------------------------------------

std::string Choices::value(int setting) const
{
    const std::map<int, std::string>::const_iterator found = m_values.find(setting);
    return found == m_values.end() ? std::string() : found->second;
}

void Choices::setValue(int setting, const std::string& value)
{
    if (setting >= 0 && setting < kSettingCount && validValue(kSettings[setting], value))
        m_values[setting] = value;
}

void Choices::forgetPresetValues()
{
    for (int i = 0; i < kSettingCount; ++i)
        if (!presetValue(kSettings[i], High).empty())
            m_values.erase(i);
}

std::string Choices::write() const
{
    std::string text = std::string(kFirstWords) + " " + std::to_string(kFormat) + "\n";
    if (m_preset != NoPreset)
        text += std::string("preset ") + presetName(m_preset) + "\n";
    for (std::map<int, std::string>::const_iterator it = m_values.begin(); it != m_values.end(); ++it)
        text += std::string(kSettings[it->first].name) + " " + it->second + "\n";
    for (std::map<int, std::string>::const_iterator it = m_waiting.begin(); it != m_waiting.end(); ++it)
        text += std::string("later ") + kSettings[it->first].name + " " + it->second + "\n";
    return text + "end\n";
}

bool Choices::read(const std::string& text, std::string& complaint)
{
    *this = Choices();
    complaint.clear();
    std::vector<std::vector<std::string> > lines;
    std::string line;
    for (std::size_t i = 0; i <= text.size(); ++i)
    {
        if (i < text.size() && text[i] != '\n')
        {
            line += text[i];
            continue;
        }
        const std::vector<std::string> parts = words(line);
        if (!parts.empty() && parts[0][0] != '#')
            lines.push_back(parts);
        line.clear();
    }
    if (lines.empty() || lines[0].size() != 3 || lines[0][0] + " " + lines[0][1] != kFirstWords)
    {
        complaint = "not a file of graphics settings";
        return false;
    }
    if (lines[0][2] != std::to_string(kFormat))
    {
        complaint = "written by another version, whose format this one does not read";
        return false;
    }
    if (lines.back().size() != 1 || lines.back()[0] != "end")
    {
        complaint = "the end of the file is missing";
        return false;
    }
    int refused = 0;
    std::string first;
    for (std::size_t i = 1; i + 1 < lines.size(); ++i)
    {
        const std::vector<std::string>& parts = lines[i];
        bool taken = false;
        if (parts.size() == 2 && parts[0] == "preset")
        {
            m_preset = presetNamed(parts[1]);
            taken = m_preset != NoPreset;
        }
        else if (parts.size() == 2 || (parts.size() == 3 && parts[0] == "later"))
        {
            const bool later = parts.size() == 3;
            const int index = settingNamed(parts[parts.size() - 2]);
            const std::string& value = parts.back();
            taken = index >= 0 && validValue(kSettings[index], value)
                 && later == (kSettings[index].place == VideoRecord);
            if (taken)
                (later ? m_waiting : m_values)[index] = value;
        }
        if (taken)
            continue;
        if (!refused++)
            for (std::size_t k = 0; k < parts[0].size() && k < 40; ++k)
                first += std::isgraph(static_cast<unsigned char>(parts[0][k])) ? parts[0][k] : '?';
    }
    if (refused)
        complaint = std::to_string(refused) + " line(s) not understood, the first one at \"" + first + "\"";
    return true;
}

// ---- the machine and the level -------------------------------------------------------------------------

Preset machinePreset(const Machine& machine)
{
    // Families whose cards are slower than their memory says.
    static const char* const kOldCards[] =
    {
        "geforce 8", "geforce 9", "geforce gt ", "geforce gts", "geforce gtx 2", "geforce gtx 4", "geforce gtx 5",
        "geforce gtx 6", "geforce gtx 7", "geforce mx", "radeon hd", "radeon r5", "radeon r7", "radeon x",
        "intel(r) hd", "intel(r) uhd"
    };
    int level = machine.videoMegabytes == 0 ? Medium
              : machine.videoMegabytes < 1500 ? Low
              : machine.videoMegabytes < 3500 ? Medium
              : machine.videoMegabytes < 7500 ? High : Ultra;
    if (machine.sharedMemory)
        level = std::min<int>(level, Low);
    std::string card = machine.card;
    for (std::size_t i = 0; i < card.size(); ++i)
        card[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(card[i])));
    for (std::size_t i = 0; i < sizeof(kOldCards) / sizeof(kOldCards[0]); ++i)
        if (card.find(kOldCards[i]) != std::string::npos)
            level = std::min<int>(level, Medium);
    if (machine.threads != 0)
        level = std::min<int>(level, machine.threads <= 2 ? Low : machine.threads <= 4 ? Medium
                                   : machine.threads < 12 ? High : Ultra);
    return static_cast<Preset>(level);
}

int levelSteps(const Level& level)
{
    // docs/graphics-settings.md, "Large levels": the levels of the game itself stay under the first line.
    int steps = 0;
    if (level.objects > 8000 || level.trees > 20000 || level.viewDistance > 1200.0f)
        steps = 1;
    if (level.objects > 25000 || level.trees > 45000)
        steps = 2;
    return steps;
}

std::string resolved(const Setting& setting, int index, const Choices& choices, const std::string& base, bool fromMod,
                     const Conditions& conditions)
{
    const Preset chosen = choices.preset() == NoPreset && conditions.presets ? Automatic : choices.preset();
    std::string value = choices.value(index);
    int steps = 0;
    if (value.empty())
        value = base;
    if (choices.value(index).empty() && chosen != NoPreset)
    {
        const std::string preset = presetValue(setting, chosen == Automatic ? conditions.machine : chosen);
        if (!preset.empty())
            value = chosen == Automatic && fromMod ? lighter(setting, base, preset) : preset;
        if (chosen == Automatic)
            steps += conditions.levelSteps;
    }
    return setting.grows ? lightened(setting, value, steps + conditions.rateSteps) : value;
}

// ---- the wanted frame rate -----------------------------------------------------------------------------

bool RateKeeper::frame(float seconds, int wantedRate)
{
    if (wantedRate <= 0)
    {
        const bool changed = m_steps != 0;
        reset();
        return changed;
    }
    if (!(seconds > 0.0f) || seconds > 0.25f)       // a level that starts, a window that was away
        return false;
    if (m_pause > 0.0f)
    {
        m_pause -= seconds;
        return false;
    }
    // Averages over about a second: the simulation makes some frames long, and those alone say nothing.
    m_time += seconds;
    ++m_frames;
    if (m_time < 1.0f)
        return false;
    const float mean = m_time / static_cast<float>(m_frames);
    const float wanted = 1.0f / static_cast<float>(wantedRate);
    m_below = mean > wanted * 1.05f ? m_below + 1 : 0;
    m_above = mean < wanted * 0.80f ? m_above + 1 : 0;
    m_time = 0.0f;
    m_frames = 0;
    const int change = m_below >= 2 && m_steps < kMostSteps ? 1 : m_above >= 10 && m_steps > 0 ? -1 : 0;
    if (!change)
        return false;
    m_steps += change;
    m_below = m_above = 0;
    m_pause = 1.0f;
    return true;
}

} // namespace graphics
} // namespace hfe
} // namespace dice

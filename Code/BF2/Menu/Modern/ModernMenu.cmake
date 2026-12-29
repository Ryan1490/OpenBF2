# [CHOSEN, not recovered] docs/graphics-settings.md. The pages drawn with RmlUi, for the Windows client and for
# Code/Tests/ModernMenu. Libraries and flags as in BF2CE's ModernMenu.cmake.

set(BF2_MODERN_MENU_DIR "${BF2_ROOT}/Menu/Modern")
set(BF2_RMLUI_DIR "${BF2_EXTERNAL_ROOT}/rmlui")
set(BF2_FREETYPE_DIR "${BF2_EXTERNAL_ROOT}/freetype")

# FreeType 2.14.3, only the modules that TrueType and OpenType fonts need.
set(bf2_freetype_sources
    base/ftbase.c base/ftbbox.c base/ftbitmap.c base/ftdebug.c base/ftglyph.c base/ftinit.c
    base/ftmm.c base/ftsynth.c base/ftsystem.c
    autofit/autofit.c cff/cff.c gzip/ftgzip.c psaux/psaux.c pshinter/pshinter.c psnames/psnames.c
    sfnt/sfnt.c smooth/smooth.c truetype/truetype.c)
list(TRANSFORM bf2_freetype_sources PREPEND "${BF2_FREETYPE_DIR}/src/")
add_library(bf2_freetype STATIC EXCLUDE_FROM_ALL ${bf2_freetype_sources})
target_include_directories(bf2_freetype PUBLIC "${BF2_FREETYPE_DIR}/include")
target_compile_definitions(bf2_freetype PRIVATE FT2_BUILD_LIBRARY _CRT_SECURE_NO_WARNINGS)
target_compile_options(bf2_freetype PRIVATE /W0)
# The letters of the HUD come from the same (docs/hud-extended.md).
set_source_files_properties("${BF2_ROOT}/Menu/HudExtended/HudFont.cpp" PROPERTIES
    INCLUDE_DIRECTORIES "${BF2_FREETYPE_DIR}/include" COMPILE_DEFINITIONS BF2_HUD_FREETYPE=1)

# RmlUi 6.3 and the side of the pages that knows it. RmlUi needs C++17; the rest of the client stays C++14, so only
# ModernMenuUi.h crosses between them.
file(GLOB bf2_rmlui_sources
    "${BF2_RMLUI_DIR}/Source/Core/*.cpp"
    "${BF2_RMLUI_DIR}/Source/Core/Elements/*.cpp"
    "${BF2_RMLUI_DIR}/Source/Core/Layout/*.cpp"
    "${BF2_RMLUI_DIR}/Source/Core/FontEngineDefault/*.cpp")
add_library(bf2_modernmenu_ui STATIC EXCLUDE_FROM_ALL
    ${bf2_rmlui_sources}
    "${BF2_MODERN_MENU_DIR}/ModernMenuRenderer.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuArrange.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuHome.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuCard.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuRules.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuDrops.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuSpawn.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuSquad.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuAsking.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuDials.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuHelp.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuArsenal.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuCommand.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuMapMenu.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuMatch.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuSounds.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuArc.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuField.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuCareerPage.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuRecord.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuStyle.cpp"
    "${BF2_MODERN_MENU_DIR}/ModernMenuUi.cpp")
target_include_directories(bf2_modernmenu_ui PRIVATE "${BF2_RMLUI_DIR}/Include")
target_compile_features(bf2_modernmenu_ui PRIVATE cxx_std_17)
# The same iterator level as the client: std::string crosses ModernMenuUi.h.
target_compile_definitions(bf2_modernmenu_ui PRIVATE
    BF2_MODERN_MENU_UI RMLUI_STATIC_LIB RMLUI_FONT_ENGINE_FREETYPE "RMLUI_VERSION=\"6.3\""
    _ITERATOR_DEBUG_LEVEL=0 _CRT_SECURE_NO_WARNINGS)
target_compile_options(bf2_modernmenu_ui PRIVATE /EHsc /bigobj /utf-8 /wd4996)
target_link_libraries(bf2_modernmenu_ui PRIVATE bf2_freetype)
foreach(target bf2_freetype bf2_modernmenu_ui)
    bf2_add_compile_debug_info(${target})
    bf2_use_static_msvc_runtime(${target})
endforeach()

if(TARGET bf2_client)
    target_sources(bf2_client PRIVATE "${BF2_MODERN_MENU_DIR}/ModernMenuFactory.cpp")
    target_compile_definitions(bf2_client PRIVATE BF2_MODERN_MENU_UI)
    target_link_libraries(bf2_client PRIVATE bf2_modernmenu_ui bf2_freetype)
    # The pages beside BF2.exe. A file of the same name in <mod>/ModernMenu is used in place of one of these.
    file(GLOB_RECURSE BF2_MODERN_MENU_PAGES CONFIGURE_DEPENDS "${BF2_MODERN_MENU_DIR}/pages/*")
    # Together with the program and after it: a build that is stopped half way leaves the old pages beside the old program.
    set_property(TARGET bf2_client APPEND PROPERTY LINK_DEPENDS ${BF2_MODERN_MENU_PAGES})
    add_custom_command(TARGET bf2_client POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${BF2_MODERN_MENU_DIR}/pages" "${BF2_CLIENT_OUTPUT_DIR}/ModernMenu"
        COMMENT "Copying our pages beside the program"
        VERBATIM)
endif()

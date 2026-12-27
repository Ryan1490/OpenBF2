# [CHOSEN, not recovered] Draws the pages of Code/BF2/Menu/Modern without the game (docs/graphics-settings.md).
#   cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -S Code/Tests/ModernMenu -B <folder> && cmake --build <folder>
#   <folder>/page_picture.exe <pages> <picture.bmp> <width> <height> [language] [background.png] [actions]
cmake_minimum_required(VERSION 3.20)
project(openbf2_page_picture C CXX)

get_filename_component(BF2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../BF2" ABSOLUTE)
set(BF2_EXTERNAL_ROOT "${BF2_ROOT}/External")
function(bf2_add_compile_debug_info target)
endfunction()
function(bf2_use_static_msvc_runtime target)
    set_property(TARGET "${target}" PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endfunction()
include("${BF2_ROOT}/Menu/Modern/ModernMenu.cmake")

add_library(page_texts STATIC page_texts.cpp)     # reads the pages themselves, so it is built as they are
target_include_directories(page_texts PRIVATE "${BF2_RMLUI_DIR}/Include")
target_compile_features(page_texts PRIVATE cxx_std_17)
target_compile_definitions(page_texts PRIVATE RMLUI_STATIC_LIB _ITERATOR_DEBUG_LEVEL=0 _CRT_SECURE_NO_WARNINGS)
target_compile_options(page_texts PRIVATE /EHsc /utf-8 /wd4996)
bf2_use_static_msvc_runtime(page_texts)

add_executable(page_picture page_picture.cpp ../../BF2/RendDX9/SoftBackground.cpp ../../BF2/RendDX9/PageFade.cpp "${BF2_ROOT}/Game/GraphicsSettings.cpp" "${BF2_ROOT}/Game/Squads/SquadRules.cpp"
    "${BF2_ROOT}/Game/MapPlan.cpp" "${BF2_ROOT}/Game/MatchRules.cpp" "${BF2_ROOT}/Game/Functions/FunctionBook.cpp" "${BF2_ROOT}/Game/Weather/Weather.cpp" "${BF2_ROOT}/Game/MapHatching.cpp" "${BF2_ROOT}/Game/MapDescription.cpp"
    "${BF2_ROOT}/Game/Arsenal/WeaponFacts.cpp"
    "${BF2_ROOT}/Game/Orders/BattlePlan.cpp" "${BF2_ROOT}/Game/Orders/OrderWheel.cpp"
    "${BF2_ROOT}/Game/Career/Career.cpp" "${BF2_ROOT}/Game/Career/Awards.cpp"
    "${BF2_ROOT}/Menu/Modern/ModernMenuCards.cpp" "${BF2_ROOT}/Game/FlagWords.cpp" "${BF2_ROOT}/Game/Pages/PageBook.cpp" "${BF2_ROOT}/Game/Pages/PageContents.cpp" "${BF2_ROOT}/Game/Pages/PageLayout.cpp" "${BF2_ROOT}/Game/Pages/PageSheets.cpp")
target_compile_features(page_picture PRIVATE cxx_std_14)
target_compile_definitions(page_picture PRIVATE _ITERATOR_DEBUG_LEVEL=0 _CRT_SECURE_NO_WARNINGS)
target_compile_options(page_picture PRIVATE /EHsc)
bf2_use_static_msvc_runtime(page_picture)
target_link_libraries(page_picture PRIVATE page_texts bf2_modernmenu_ui bf2_freetype d3d9 user32 gdi32)

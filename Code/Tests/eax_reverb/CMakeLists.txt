# [TEMP] [CHOSEN, not recovered] Real BF2Audio bodies with an output-free platform seam.
set(audio_sources "${BF2_ROOT}/Sound/NullSound.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/runtime.cpp"
    "${PROJECT_SOURCE_DIR}/Code/RendDX9Abi/BfMemory.cpp")
foreach(name Ambient BfOpenAL BfSoundEngine Music OpenALProvider OpenALSample Reverb Sample Sound
        SoundDefaults SoundEvaluator SoundFile SoundTrigger WavFileFormat)
    list(APPEND audio_sources "${BF2_ROOT}/Sound/SoundEngine/${name}.cpp")
endforeach()
set(decoder_sources "${BF2_EXTERNAL_ROOT}/libogg-1.3.6/src/bitwise.c"
    "${BF2_EXTERNAL_ROOT}/libogg-1.3.6/src/framing.c")
foreach(name analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0
        mdct psy registry res0 sharedbook smallft synthesis vorbisfile window)
    list(APPEND decoder_sources "${BF2_EXTERNAL_ROOT}/libvorbis-1.3.7/lib/${name}.c")
endforeach()
add_library(bf2_eax_decoder STATIC EXCLUDE_FROM_ALL ${decoder_sources})
bf2_configure_c_target(bf2_eax_decoder)
bf2_set_image(bf2_eax_decoder 0)
target_include_directories(bf2_eax_decoder PRIVATE "${BF2_EXTERNAL_ROOT}/libogg-1.3.6/include"
    "${BF2_EXTERNAL_ROOT}/libvorbis-1.3.7/include" "${BF2_EXTERNAL_ROOT}/libvorbis-1.3.7/lib")
add_executable(bf2_eax_reverb_check EXCLUDE_FROM_ALL ${audio_sources})
set_target_properties(bf2_eax_reverb_check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
bf2_configure_cpp_target(bf2_eax_reverb_check)
bf2_set_platform_compat(bf2_eax_reverb_check)
bf2_set_image(bf2_eax_reverb_check 0)
target_compile_definitions(bf2_eax_reverb_check PRIVATE BF2_IMAGE_BF2AUDIO=1 _ITERATOR_DEBUG_LEVEL=0)
if(NOT WIN32)
    target_compile_definitions(bf2_eax_reverb_check PRIVATE BF2_STATIC_PLUGINS=1 BF2_PLATFORM_POSIX)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(bf2_eax_reverb_check PRIVATE BF2_LINUX_CLIENT=1)
endif()
target_include_directories(bf2_eax_reverb_check PRIVATE "${BF2_ROOT}/Sound/SoundEngine"
    "${BF2_EXTERNAL_ROOT}/libogg-1.3.6/include" "${BF2_EXTERNAL_ROOT}/libvorbis-1.3.7/include")
target_link_libraries(bf2_eax_reverb_check PRIVATE bf2_eax_decoder ${CMAKE_DL_LIBS})
set_property(TARGET bf2_eax_reverb_check bf2_eax_decoder PROPERTY FOLDER "Checks")

# What a sound reads once its object is gone. The same bodies, with the platform of the library.
if(WIN32)
    set(owner_sources ${audio_sources} "${BF2_ROOT}/Sound/SoundEngine/Win32System.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/sound_owner.cpp")
    list(REMOVE_ITEM owner_sources "${CMAKE_CURRENT_SOURCE_DIR}/runtime.cpp")
    add_executable(bf2_sound_owner_check EXCLUDE_FROM_ALL ${owner_sources})
    set_target_properties(bf2_sound_owner_check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" FOLDER "Checks")
    bf2_configure_cpp_target(bf2_sound_owner_check)
    bf2_set_platform_compat(bf2_sound_owner_check)
    bf2_set_image(bf2_sound_owner_check 0)
    target_compile_definitions(bf2_sound_owner_check PRIVATE BF2_IMAGE_BF2AUDIO=1 _ITERATOR_DEBUG_LEVEL=0)
    target_include_directories(bf2_sound_owner_check PRIVATE "${BF2_ROOT}/Sound/SoundEngine"
        "${BF2_EXTERNAL_ROOT}/libogg-1.3.6/include" "${BF2_EXTERNAL_ROOT}/libvorbis-1.3.7/include")
    target_link_libraries(bf2_sound_owner_check PRIVATE bf2_eax_decoder dsound winmm user32 ole32)
endif()
if(BUILD_TESTING)
    if(TARGET bf2_sound_owner_check)
        add_test(NAME bf2_sound_owner_check COMMAND bf2_sound_owner_check)
    endif()
    add_test(NAME bf2_eax_reverb_check COMMAND bf2_eax_reverb_check "${BF2_OPENAL_SOFT_LIBRARY}"
        "${CMAKE_CURRENT_SOURCE_DIR}/indoor.eax" --patched)
    set_tests_properties(bf2_eax_reverb_check PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The VST3 itself (JUCE). The bundle holds everything it needs:
#   Bebo Sampler.vst3/Contents/x86_64-win/Bebo Sampler.vst3   the plugin, with FFmpeg's libraries next to it
#   Bebo Sampler.vst3/Contents/Resources/ToboSampler.jsfx     the sampler (the sound code as in REAPER, the panel's colours changed)
#   Bebo Sampler.vst3/Contents/Resources/gfx/*.png            the panel's still parts
set(JUCE_MODULES_ONLY OFF)
set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${TOBO_DEPS}/JUCE" JUCE EXCLUDE_FROM_ALL)

juce_add_plugin(ToboSampler
    PRODUCT_NAME "Bebo Sampler"
    PLUGIN_NAME "Bebo Sampler"
    DESCRIPTION "Bebo Sampler: a sampler that plays video, after TOBO SAMPLER"
    COMPANY_NAME "Bebo"
    COMPANY_WEBSITE "https://github.com/benrucker/ToboSampler"
    BUNDLE_ID "com.bebo.sampler"
    PLUGIN_MANUFACTURER_CODE Bebo
    PLUGIN_CODE BbSm
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Sampler
    VST3_AUTO_MANIFEST TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(ToboSampler PRIVATE
    "src/plugin/About.cpp"
    "src/plugin/About.h"
    "src/plugin/Processor.cpp"
    "src/plugin/Processor.h"
    "src/plugin/Editor.cpp"
    "src/plugin/Editor.h"
    "src/plugin/PanelView.cpp"
    "src/plugin/PanelView.h"
    "src/plugin/Shown.cpp"
    "src/plugin/Shown.h"
    "src/plugin/StageWindow.cpp"
    "src/plugin/StageWindow.h"
    "src/plugin/VideoDock.cpp"
    "src/plugin/VideoDock.h"
    "src/plugin/Theme.h"
    "src/video/VideoSource.cpp"
    "src/video/VideoSource.h"
    "src/video/Compose.cpp"
    "src/video/Compose.h"
    "src/video/Monitor.cpp"
    "src/video/Monitor.h"
    "src/video/Stage.cpp"
    "src/video/Stage.h"
    "src/video/Capture.cpp"
    "src/video/Capture.h"
    "src/video/Export.cpp"
    "src/video/Export.h")

target_compile_definitions(ToboSampler PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    TOBO_VERSION="${PROJECT_VERSION}")

target_link_libraries(ToboSampler
    PRIVATE
        tobo_engine
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# The FFmpeg libraries sit beside the plugin, where a host's plain LoadLibrary does not look: with them as ordinary
# imports the plugin fails to load at all (Live: "error 126"). They have to be delay-loaded by the plugin's own link;
# the option on tobo_engine does not travel through the ToboSampler library to this target.
if(MSVC)
    target_link_options(ToboSampler_VST3 PRIVATE
        "/DELAYLOAD:avformat-62.dll" "/DELAYLOAD:avcodec-62.dll" "/DELAYLOAD:avutil-60.dll"
        "/DELAYLOAD:swscale-9.dll" "/DELAYLOAD:swresample-6.dll")
    target_link_libraries(ToboSampler_VST3 PRIVATE delayimp)
endif()

# ---- the bundle's own files ----
# (before the link: JUCE writes the bundle's manifest after it by loading the plugin, which should find its files)
set(TOBO_BUNDLE "$<TARGET_FILE_DIR:ToboSampler_VST3>/../..")
set(TOBO_THEME_DIR "${CMAKE_CURRENT_BINARY_DIR}/theme")
find_package(Python3 COMPONENTS Interpreter REQUIRED)
file(GLOB _plates "${TOBO_REPO}/gfx/*.png")
add_custom_command(
    OUTPUT "${TOBO_THEME_DIR}/stamp.txt"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_theme.py"
            "${TOBO_REPO}/ToboSampler.jsfx" "${TOBO_REPO}/gfx" "${TOBO_THEME_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${TOBO_THEME_DIR}/stamp.txt"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_theme.py" "${TOBO_REPO}/ToboSampler.jsfx" ${_plates}
    COMMENT "The panel in its dark colours (the JSFX's drawing code and its pictures)"
    VERBATIM)
# (the copies run at every build: a change to the pictures alone links nothing, so the PRE_LINK step below would miss it;
# the test's copy too, or it shows the panel as it was when the test was last linked)
set(TOBO_PT_DIR "${CMAKE_CURRENT_BINARY_DIR}/plugintest")
set(TOBO_BUNDLE_RES "${CMAKE_CURRENT_BINARY_DIR}/ToboSampler_artefacts/$<CONFIG>/VST3/Bebo Sampler.vst3/Contents/Resources")
add_custom_target(tobo_theme DEPENDS "${TOBO_THEME_DIR}/stamp.txt"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${TOBO_BUNDLE_RES}/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TOBO_THEME_DIR}/ToboSampler.jsfx" "${TOBO_BUNDLE_RES}/ToboSampler.jsfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${TOBO_THEME_DIR}/gfx" "${TOBO_BUNDLE_RES}/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY.md" "${TOBO_BUNDLE_RES}/THIRD_PARTY.md"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TOBO_REPO}/LICENSE_Saike_filters.txt" "${TOBO_BUNDLE_RES}/LICENSE_Saike_filters.txt"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${TOBO_PT_DIR}/Resources/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TOBO_THEME_DIR}/ToboSampler.jsfx" "${TOBO_PT_DIR}/Resources/ToboSampler.jsfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${TOBO_THEME_DIR}/gfx" "${TOBO_PT_DIR}/Resources/gfx"
    VERBATIM)
add_dependencies(ToboSampler_VST3 tobo_theme)

add_custom_command(TARGET ToboSampler_VST3 PRE_LINK
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${TOBO_BUNDLE}/Contents/Resources/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TOBO_THEME_DIR}/ToboSampler.jsfx" "${TOBO_BUNDLE}/Contents/Resources/ToboSampler.jsfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${TOBO_THEME_DIR}/gfx" "${TOBO_BUNDLE}/Contents/Resources/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TOBO_REPO}/LICENSE" "${TOBO_BUNDLE}/Contents/Resources/LICENSE.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY.md" "${TOBO_BUNDLE}/Contents/Resources/THIRD_PARTY.md"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${TOBO_FFMPEG_DLLS} "$<TARGET_FILE_DIR:ToboSampler_VST3>"
    VERBATIM)

# ---- the plugin without a host (tests/plugintest.cpp): the same code, with its files laid out as in the bundle ----
add_executable(tobo_plugintest "tests/plugintest.cpp")
target_link_libraries(tobo_plugintest PRIVATE ToboSampler tobo_engine juce::juce_audio_utils juce::juce_gui_extra)
target_include_directories(tobo_plugintest PRIVATE "src")
set_target_properties(tobo_plugintest PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TOBO_PT_DIR}/bin")
add_dependencies(tobo_plugintest tobo_theme)
add_custom_command(TARGET tobo_plugintest POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${TOBO_PT_DIR}/Resources/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TOBO_THEME_DIR}/ToboSampler.jsfx" "${TOBO_PT_DIR}/Resources/ToboSampler.jsfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${TOBO_THEME_DIR}/gfx" "${TOBO_PT_DIR}/Resources/gfx"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${TOBO_FFMPEG_DLLS} "${TOBO_PT_DIR}/bin"
    VERBATIM)

# ---- the built plugin in a host (tests/hosttest.cpp): JUCE's VST3 host loads the bundle and plays it MPE ----
juce_add_console_app(tobo_hosttest PRODUCT_NAME "tobo_hosttest")
target_sources(tobo_hosttest PRIVATE "tests/hosttest.cpp")
target_compile_definitions(tobo_hosttest PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
target_link_libraries(tobo_hosttest
    PRIVATE
        tobo_engine
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags)
add_dependencies(tobo_hosttest ToboSampler_VST3)

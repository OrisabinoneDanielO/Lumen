# Tests run offscreen with the software Qt Quick renderer. On Windows the
# offscreen platform reads fonts from a folder
# (Qt's lib/fonts by default, which Qt no longer ships); give it Windows'.
# The computer's reduce motion and high contrast settings are not read in
# tests (each test that needs them sets them): results never depend on the
# machine.
set(lumen_test_env QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software LUMEN_REDUCE_MOTION=0 LUMEN_HIGH_CONTRAST=0)
if(WIN32)
    file(TO_CMAKE_PATH "$ENV{WINDIR}/Fonts" windows_fonts)
    list(APPEND lumen_test_env "QT_QPA_FONTDIR=${windows_fonts}")
endif()

# Each test is a Qt Test executable registered with CTest.
function(lumen_add_test name)
    qt_add_executable(${name} ${ARGN})
    set_target_properties(${name} PROPERTIES MACOSX_BUNDLE FALSE WIN32_EXECUTABLE FALSE)
    target_link_libraries(${name} PRIVATE Qt6::Test lumen_warnings)
    add_test(NAME ${name} COMMAND ${name})
    # Run without a display on every OS, with the software Qt Quick renderer.
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "${lumen_test_env}"
        TIMEOUT 60)
endfunction()

# Test data shared by the operator tests: the mockup's sample service.
add_library(lumen_test_support STATIC support/sampleservice.cpp)
target_include_directories(lumen_test_support PUBLIC support)
target_link_libraries(lumen_test_support PUBLIC Lumen::Operator PRIVATE lumen_warnings)

# Can Qt Quick draw glass here? Asked in a child process by the glass tests
# (tests/support/gpuprobe.h), so a graphics backend that crashes only ends
# the probe and the tests skip with its reason.
qt_add_executable(lumen_gpu_probe support/gpuprobe_main.cpp)
set_target_properties(lumen_gpu_probe PROPERTIES MACOSX_BUNDLE FALSE WIN32_EXECUTABLE FALSE)
target_link_libraries(lumen_gpu_probe PRIVATE Qt6::Quick Qt6::Qml)
function(lumen_uses_gpu_probe target)
    target_compile_definitions(${target} PRIVATE LUMEN_GPU_PROBE="$<TARGET_FILE:lumen_gpu_probe>")
    add_dependencies(${target} lumen_gpu_probe)
endfunction()

lumen_add_test(tst_core tst_core.cpp)
target_link_libraries(tst_core PRIVATE Lumen::Core)
target_compile_definitions(tst_core PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")

lumen_add_test(tst_mainwindow tst_mainwindow.cpp)
target_link_libraries(tst_mainwindow PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick)

lumen_add_test(tst_qrcode tst_qrcode.cpp)
target_link_libraries(tst_qrcode PRIVATE Lumen::Core)

lumen_add_test(tst_database tst_database.cpp)
target_link_libraries(tst_database PRIVATE Lumen::Data)

lumen_add_test(tst_repositories tst_repositories.cpp)
target_link_libraries(tst_repositories PRIVATE Lumen::Data)

# The render process executable must build and run on every platform.
# (Since batch 3 it is a GUI app, so it needs the offscreen platform here.)
add_test(NAME render_stub_runs COMMAND lumen-render --version)
set_tests_properties(render_stub_runs PROPERTIES
    PASS_REGULAR_EXPRESSION "lumen-render ${PROJECT_VERSION}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30)

# Render process (batch 3).
lumen_add_test(tst_screen_choice tst_screen_choice.cpp)
target_link_libraries(tst_screen_choice PRIVATE lumen_render_lib)

# Projector recovery on virtual screens plugged in and out (QPA private API).
lumen_add_test(tst_projector tst_projector.cpp)
target_link_libraries(tst_projector PRIVATE lumen_render_lib Qt6::GuiPrivate)

lumen_add_test(tst_render_scene tst_render_scene.cpp rendercheck.h)
target_link_libraries(tst_render_scene PRIVATE lumen_render_lib)

lumen_add_test(tst_render_server tst_render_server.cpp rendercheck.h)
target_link_libraries(tst_render_server PRIVATE lumen_render_lib)

# Show controller and layers (batch 4).
lumen_add_test(tst_show_controller tst_show_controller.cpp)
target_link_libraries(tst_show_controller PRIVATE Lumen::Show)

lumen_add_test(tst_render_layers tst_render_layers.cpp rendercheck.h)
target_link_libraries(tst_render_layers PRIVATE lumen_render_lib)

lumen_add_test(tst_output_shape tst_output_shape.cpp rendercheck.h)
target_link_libraries(tst_output_shape PRIVATE lumen_render_lib)
target_compile_definitions(tst_output_shape PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# Outputs on large TVs: drawn at the screen's own pixels on 1080p and 4K
# screens, at 100%, 150% and 200% scaling (QT_SCALE_FACTOR).
lumen_add_test(tst_output_clarity tst_output_clarity.cpp rendercheck.h)
target_link_libraries(tst_output_clarity PRIVATE lumen_render_lib)
target_compile_definitions(tst_output_clarity PRIVATE LUMEN_BACKDROP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/backdrops")
set_tests_properties(tst_output_clarity PROPERTIES ENVIRONMENT "${lumen_test_env};QT_SCALE_FACTOR=1" TIMEOUT 120
    RESOURCE_LOCK output_clarity_screens) # the runs share one screens file
foreach(scale 1.5 2)
    string(REPLACE "." "_" scale_name ${scale})
    add_test(NAME tst_output_clarity_scale_${scale_name} COMMAND tst_output_clarity)
    set_tests_properties(tst_output_clarity_scale_${scale_name} PROPERTIES
        ENVIRONMENT "${lumen_test_env};QT_SCALE_FACTOR=${scale}" TIMEOUT 120
        RESOURCE_LOCK output_clarity_screens)
endforeach()

# Done when: scripted commands produce the expected frames.
lumen_add_test(tst_show_script tst_show_script.cpp rendercheck.h)
target_link_libraries(tst_show_script PRIVATE Lumen::Show Qt6::Gui)
target_compile_definitions(tst_show_script PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_SCRIPTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_show_script lumen-render)

# Operator UI shell (batch 5).
lumen_add_test(tst_operator tst_operator.cpp)
target_link_libraries(tst_operator PRIVATE Lumen::Operator lumen_test_support)

lumen_add_test(tst_operator_window tst_operator_window.cpp operatorharness.h)
target_link_libraries(tst_operator_window PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)

# Done when: clicking or pressing Space sends a slide live in under 50 ms.
lumen_add_test(tst_send_live_latency tst_send_live_latency.cpp operatorharness.h)
target_link_libraries(tst_send_live_latency PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_send_live_latency PRIVATE LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>")
add_dependencies(tst_send_live_latency lumen-render)
lumen_uses_gpu_probe(tst_send_live_latency)

# Done when (batch 3): killing the UI process leaves the last frame on screen.
lumen_add_test(tst_render_survives_ui_kill tst_render_survives_ui_kill.cpp rendercheck.h)
target_link_libraries(tst_render_survives_ui_kill PRIVATE Lumen::RenderLink Qt6::Gui)
target_compile_definitions(tst_render_survives_ui_kill PRIVATE
    LUMEN_APP_PATH="$<TARGET_FILE:lumen>"
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_TEST_LOGO="${CMAKE_CURRENT_SOURCE_DIR}/data/media/bars-720p.png")
add_dependencies(tst_render_survives_ui_kill lumen lumen-render)

# Song library (batch 6).
lumen_add_test(tst_song_import tst_song_import.cpp)
target_link_libraries(tst_song_import PRIVATE Lumen::Songs Qt6::GuiPrivate)

# Done when: 20 sample songs import and display correctly.
lumen_add_test(tst_song_samples tst_song_samples.cpp operatorharness.h)
target_link_libraries(tst_song_samples PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::Songs Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_song_samples PRIVATE LUMEN_SONGS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/songs")

# Scripture (batch 7).
lumen_add_test(tst_scripture tst_scripture.cpp)
target_link_libraries(tst_scripture PRIVATE Lumen::Scripture)

# Done when: "jn 3 16-18" shows the right verses in every bundled Bible.
lumen_add_test(tst_scripture_bundled tst_scripture_bundled.cpp operatorharness.h)
target_link_libraries(tst_scripture_bundled PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest Qt6::Network)
target_compile_definitions(tst_scripture_bundled PRIVATE
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media"
    LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}"
    LUMEN_BIBLES_MANIFEST="${CMAKE_SOURCE_DIR}/bibles/manifest.json")
add_dependencies(tst_scripture_bundled bibles)
# 44 Bibles: slow under the sanitizers (over 60 s on CI).
set_tests_properties(tst_scripture_bundled PROPERTIES TIMEOUT 360) # 63 window tests; several times slower under the sanitizers

# Scripture emphasis (bold, underline, colour on chosen words, kept with the
# passage) and verse-by-verse auto-advance.
lumen_add_test(tst_scripture_extras tst_scripture_extras.cpp operatorharness.h)
target_link_libraries(tst_scripture_extras PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_scripture_extras PRIVATE
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media"
    LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_scripture_extras bibles)
set_tests_properties(tst_scripture_extras PROPERTIES TIMEOUT 180)

# Themes (batch 8). Done when: long verses fit; diacritics render correctly.
lumen_add_test(tst_theme_fit tst_theme_fit.cpp)
target_link_libraries(tst_theme_fit PRIVATE lumen_render_lib Lumen::Operator lumen_test_support Qt6::QuickTest)
target_compile_definitions(tst_theme_fit PRIVATE LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_theme_fit bibles)
set_tests_properties(tst_theme_fit PROPERTIES TIMEOUT 180)

lumen_add_test(tst_fonts_paths tst_fonts_paths.cpp operatorharness.h)
target_link_libraries(tst_fonts_paths PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_fonts_paths PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_fonts_paths PROPERTIES TIMEOUT 120)

lumen_add_test(tst_themes tst_themes.cpp operatorharness.h)
target_link_libraries(tst_themes PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_themes PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# Media (batch 9).
lumen_add_test(tst_video_playback tst_video_playback.cpp)
target_link_libraries(tst_video_playback PRIVATE lumen_render_lib)
target_compile_definitions(tst_video_playback PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_video_playback PROPERTIES TIMEOUT 120)

# Done when: a 2-hour loop plays with zero dropped frames on the reference PC.
# Routine runs play 2 minutes; set LUMEN_SOAK_SECONDS=7200 for the full run.
lumen_add_test(tst_video_soak tst_video_soak.cpp)
target_link_libraries(tst_video_soak PRIVATE Lumen::RenderLink Lumen::Core)
target_compile_definitions(tst_video_soak PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_video_soak lumen-render)
set_tests_properties(tst_video_soak PROPERTIES TIMEOUT 300)

# Requirement: a video preloaded in Preview starts in under 200 ms.
lumen_add_test(tst_video_start tst_video_start.cpp)
target_link_libraries(tst_video_start PRIVATE Lumen::RenderLink Lumen::Core)
target_compile_definitions(tst_video_start PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_video_start lumen-render)

# Smooth playback: few long gaps between a looping video's frames.
lumen_add_test(tst_frame_timing tst_frame_timing.cpp)
target_link_libraries(tst_frame_timing PRIVATE Lumen::RenderLink Lumen::Core)
target_compile_definitions(tst_frame_timing PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_frame_timing lumen-render)

# Importing media, media slides, motion backgrounds and the Media tab.
lumen_add_test(tst_media tst_media.cpp operatorharness.h)
target_link_libraries(tst_media PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_media PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_media PROPERTIES TIMEOUT 120)

# Remove song, with Undo: plans, search and what is on screen.
lumen_add_test(tst_remove_song tst_remove_song.cpp operatorharness.h)
target_link_libraries(tst_remove_song PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_remove_song PROPERTIES TIMEOUT 120)

# Presentations (batch 10). Done when: sample decks import with the right
# slide count and order.
lumen_add_test(tst_presentations tst_presentations.cpp operatorharness.h)
target_link_libraries(tst_presentations PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_presentations PRIVATE LUMEN_DECKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/decks")
set_tests_properties(tst_presentations PROPERTIES TIMEOUT 300)

# Service plans, .lumen files, autosave and backups (batch 11).
# Done when: a plan survives a crash and restores from backup.
lumen_add_test(tst_plans tst_plans.cpp operatorharness.h)
target_link_libraries(tst_plans PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_plans PRIVATE
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media"
    LUMEN_DECKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/decks")
set_tests_properties(tst_plans PROPERTIES TIMEOUT 180)

# Plan templates, the run sheet (PDF and text), and plans imported from
# OpenLP (.osz, .osj) or a list (.txt, .csv, Planning Center CSV).
lumen_add_test(tst_plan_extras tst_plan_extras.cpp operatorharness.h)
target_link_libraries(tst_plan_extras PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick
                      Qt6::QuickTest Qt6::Pdf Qt6::GuiPrivate)
target_compile_definitions(tst_plan_extras PRIVATE LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_plan_extras bibles)
set_tests_properties(tst_plan_extras PROPERTIES TIMEOUT 180)

# Timers and basic messages (batch 12).
lumen_add_test(tst_timers tst_timers.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_timers PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_timers PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# The MVP stand-in (batch 12): a whole scripted service on the real renderer
# with zero output failures. LUMEN_REHEARSAL_SECONDS=3600 for a full hour.
lumen_add_test(tst_rehearsal tst_rehearsal.cpp operatorharness.h)
target_link_libraries(tst_rehearsal PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_rehearsal PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media"
    LUMEN_DECKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/decks")
add_dependencies(tst_rehearsal lumen-render)
set_tests_properties(tst_rehearsal PROPERTIES TIMEOUT 300)

# Offline check (batch 12, Linux): the app and renderer open no internet
# sockets, and run with no network at all.
if(UNIX AND NOT APPLE)
    add_test(NAME offline_check COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/offline_check.sh $<TARGET_FILE:lumen>)
    set_tests_properties(offline_check PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()

# Stage display (batch 13). Done when: current, next, clock and message show
# on a second screen.
lumen_add_test(tst_stage tst_stage.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_stage PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_stage PRIVATE LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>")
add_dependencies(tst_stage lumen-render)

# Announcement loop and private notes (0.3.3).
lumen_add_test(tst_loop_notes tst_loop_notes.cpp operatorharness.h)
target_link_libraries(tst_loop_notes PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_loop_notes PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# Live camera input (0.4): off by default, no camera needed.
lumen_add_test(tst_camera tst_camera.cpp operatorharness.h)
target_link_libraries(tst_camera PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)

# Props, lower thirds and messages with fields (batch 14). Done when: props
# persist across slides and clear independently.
lumen_add_test(tst_props tst_props.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_props PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_props PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_props PROPERTIES TIMEOUT 180)

# Stream output with alpha, key and fill, NDI plugin (batch 15). Done when:
# the stream output shows only Slide and Props on transparency.
lumen_add_test(tst_stream tst_stream.cpp rendercheck.h)
target_link_libraries(tst_stream PRIVATE lumen_render_lib Lumen::RenderLink Lumen::Show Lumen::Operator lumen_test_support)
target_compile_definitions(tst_stream PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_stream lumen-render)

# The slide editor (batch 16). Done when: every element type can be added,
# styled and saved.
lumen_add_test(tst_editor tst_editor.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_editor PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_editor PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# Free-form slides: element JSON, old slides unchanged, move/resize/snap,
# z-order, undo and redo, and the output drawing a text element.
lumen_add_test(tst_slide_editor tst_slide_editor.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_slide_editor PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_slide_editor PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# The song words dialog: reading typed words into parts and slides, adding
# and editing songs (library and plan), the song's own look, small screens.
lumen_add_test(tst_song_words tst_song_words.cpp operatorharness.h)
target_link_libraries(tst_song_words PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_song_words PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# Importing from EasyWorship, ProPresenter and OpenLP (batch 17). Done when:
# libraries from each import without errors.
lumen_add_test(tst_foreign_import tst_foreign_import.cpp)
target_link_libraries(tst_foreign_import PRIVATE Lumen::Songs)
target_compile_definitions(tst_foreign_import PRIVATE LUMEN_LIBRARIES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/libraries")

# Library and plan sharing on the local network (batch 18). Done when: two
# PCs exchange a plan with no internet connection.
lumen_add_test(tst_sharing tst_sharing.cpp)
target_link_libraries(tst_sharing PRIVATE Lumen::Operator lumen_test_support Qt6::Test)
if(UNIX AND NOT APPLE)
    # The same, with no network at all but loopback.
    add_test(NAME tst_sharing_offline COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/no_network.sh $<TARGET_FILE:tst_sharing>)
    set_tests_properties(tst_sharing_offline PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Phone remote, MIDI and OSC (batch 19). Done when: a remote and a MIDI
# controller drive slides on the LAN.
lumen_add_test(tst_remote tst_remote.cpp operatorharness.h)
target_link_libraries(tst_remote PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest Qt6::Network)
if(TARGET lumen_rtmidi)
    target_link_libraries(tst_remote PRIVATE lumen_rtmidi)
    target_compile_definitions(tst_remote PRIVATE LUMEN_HAVE_MIDI)
endif()

# Timecode cues (batch 20). Done when: slides follow a backing track to the
# frame.
lumen_add_test(tst_timecode tst_timecode.cpp operatorharness.h)
target_link_libraries(tst_timecode PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_timecode PROPERTIES TIMEOUT 120)

# The installed-layout check (lumen --check-install) from the build folder,
# where lumen-render and bibles.db sit beside lumen as in an install.
add_test(NAME lumen_check_install COMMAND lumen --check-install)
set_tests_properties(lumen_check_install PROPERTIES
    ENVIRONMENT "${lumen_test_env}"
    TIMEOUT 60)

# Speed checks against the reference hardware (support/timing.h): CI's macOS
# job runs these separately, as advisory.
set_tests_properties(tst_render_scene tst_video_start tst_video_soak tst_frame_timing tst_rehearsal tst_timecode PROPERTIES LABELS timing)

# The screen setup: which screen is the main output and which the stage
# display, on three virtual screens; the renderer moves and labels itself.
lumen_add_test(tst_screens tst_screens.cpp operatorharness.h)
target_link_libraries(tst_screens PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_screens PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_APP_PATH="$<TARGET_FILE:lumen>")
add_dependencies(tst_screens lumen-render lumen)
set_tests_properties(tst_screens PROPERTIES TIMEOUT 120)

# Custom stage layouts (which elements show and where) and screen sets (the
# outputs' screens saved under a name), on three virtual screens.
lumen_add_test(tst_chords_stage tst_chords_stage.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_chords_stage PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_chords_stage PRIVATE LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>")
add_dependencies(tst_chords_stage lumen-render)

lumen_add_test(tst_stage_layouts tst_stage_layouts.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_stage_layouts PRIVATE lumen_render_lib lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::RenderLink Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_stage_layouts PRIVATE LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>")
add_dependencies(tst_stage_layouts lumen-render)

# Optional update checks: off until asked; newer, same, older, no release,
# nonsense and no answer, against a local stand-in for GitHub.
lumen_add_test(tst_updates tst_updates.cpp operatorharness.h)
target_link_libraries(tst_updates PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest Qt6::Network)

# Copy diagnostics and the rolling log file.
lumen_add_test(tst_diagnostics tst_diagnostics.cpp operatorharness.h)
target_link_libraries(tst_diagnostics PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::Core Qt6::Quick Qt6::QuickTest)

# Scheduled backups: interval, pruning, second folder, media, restore, Settings.
lumen_add_test(tst_backups tst_backups.cpp operatorharness.h)
target_link_libraries(tst_backups PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Lumen::Core Qt6::Quick Qt6::QuickTest)

# MIDI timecode: arithmetic (drop-frame too) and the quarter-frame decoder.
lumen_add_test(tst_mtc tst_mtc.cpp)
target_link_libraries(tst_mtc PRIVATE Lumen::Core)

# Timecode cues following MIDI timecode: frame by frame on a stepped clock,
# stopping, locating back, and a real virtual MIDI device.
lumen_add_test(tst_mtc_cues tst_mtc_cues.cpp)
target_link_libraries(tst_mtc_cues PRIVATE lumen_render_lib Qt6::Quick)
if(TARGET lumen_rtmidi)
    target_link_libraries(tst_mtc_cues PRIVATE lumen_rtmidi)
    target_compile_definitions(tst_mtc_cues PRIVATE LUMEN_HAVE_MIDI)
endif()

# Chords in lyrics and transposition.
lumen_add_test(tst_chords tst_chords.cpp)
target_link_libraries(tst_chords PRIVATE Lumen::Songs)

# Two operators, one screen: a laptop sends to the projector computer's screen.
lumen_add_test(tst_shared_screen tst_shared_screen.cpp)
target_link_libraries(tst_shared_screen PRIVATE Lumen::Operator Qt6::Test)
target_compile_definitions(tst_shared_screen PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")

# The free songs every library starts with.
lumen_add_test(tst_free_songs tst_free_songs.cpp)
target_link_libraries(tst_free_songs PRIVATE Lumen::Operator Lumen::Songs)

# The firewalld service file must be well-formed XML (firewalld refuses to
# reload otherwise; a "--" in a comment once broke it).
if(UNIX AND NOT APPLE)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME firewalld_service_xml
                 COMMAND ${Python3_EXECUTABLE} -I -c "import sys, xml.dom.minidom as m; d = m.parse(sys.argv[1]); assert d.documentElement.tagName == 'service'; assert len(d.getElementsByTagName('port')) == 4"
                         ${CMAKE_SOURCE_DIR}/packaging/linux/lumen-presenter-firewalld.xml)
    endif()
endif()

# The operator window opens inside the screen's usable area (not under the
# taskbar), and a saved place is brought back onto the screen.
lumen_add_test(tst_window_placement tst_window_placement.cpp)
target_link_libraries(tst_window_placement PRIVATE Lumen::Operator Qt6::Gui)

# The operator window at the sizes of common (mostly Windows) screens, less
# the taskbar and title bar, including 125% and 150% display scaling.
lumen_add_test(tst_window_sizes tst_window_sizes.cpp operatorharness.h)
target_link_libraries(tst_window_sizes PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_window_sizes PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_window_sizes PROPERTIES TIMEOUT 180 RESOURCE_LOCK window_sizes_settings)
# The same checks at 125%, 150% and 200% display scaling (the window sizes
# are the monitors' pixels divided by the scale).
foreach(scale 1.25 1.5 2)
    string(REPLACE "." "_" scale_name ${scale})
    add_test(NAME tst_window_sizes_scale_${scale_name} COMMAND tst_window_sizes everythingFits savedPanelSizesFitSmallWindows)
    set_tests_properties(tst_window_sizes_scale_${scale_name} PROPERTIES
        ENVIRONMENT "${lumen_test_env};QT_SCALE_FACTOR=${scale}" TIMEOUT 240
        RESOURCE_LOCK window_sizes_settings) # the runs share one settings file
endforeach()

# The Classic layout (default): large Live, library preview, sidebar, sorting.
lumen_add_test(tst_classic_layout tst_classic_layout.cpp operatorharness.h)
target_link_libraries(tst_classic_layout PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_classic_layout PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_classic_layout PROPERTIES TIMEOUT 180)

# Appearance (liquid glass Phases 0 and 1): no colour outside Theme.qml;
# System/Light/Dark remembered, repainting both windows, text contrast AA.
lumen_add_test(tst_ui_colours tst_ui_colours.cpp)
target_compile_definitions(tst_ui_colours PRIVATE
    LUMEN_UI_DIR="${CMAKE_SOURCE_DIR}/app/ui"
    LUMEN_COLOUR_ALLOWLIST="${CMAKE_CURRENT_SOURCE_DIR}/data/ui-colour-allowlist.txt")

# 0.4: Show advanced options, first-start Extras page, bilingual second line, video preview setting.
lumen_add_test(tst_quick_finder tst_quick_finder.cpp operatorharness.h)
target_link_libraries(tst_quick_finder PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_quick_finder PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
lumen_add_test(tst_settings_window tst_settings_window.cpp operatorharness.h)
target_link_libraries(tst_settings_window PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_quick_finder tst_settings_window PROPERTIES TIMEOUT 180)
lumen_add_test(tst_extras_settings tst_extras_settings.cpp operatorharness.h)
target_link_libraries(tst_extras_settings PRIVATE lumen_ui lumen_uiplugin lumen_render_lib Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_extras_settings PROPERTIES TIMEOUT 120)

lumen_add_test(tst_appearance tst_appearance.cpp operatorharness.h)
target_link_libraries(tst_appearance PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_appearance PRIVATE LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_appearance bibles)
set_tests_properties(tst_appearance PROPERTIES TIMEOUT 120)

# Glass (liquid glass Phase 3) as it is drawn: needs a GPU renderer, so these
# ask for Qt RHI (the offscreen platform otherwise picks the software
# renderer) and skip where it cannot draw (tests/support/gpuprobe.h).
set(lumen_gpu_test_env ${lumen_test_env})
list(TRANSFORM lumen_gpu_test_env REPLACE "^QT_QUICK_BACKEND=software$" "QT_QUICK_BACKEND=rhi")
# "Keep readable" on hard backgrounds: what is measured behind the words.
lumen_add_test(tst_backdrop_measure tst_backdrop_measure.cpp support/gpuprobe.h)
target_link_libraries(tst_backdrop_measure PRIVATE lumen_render_lib)
target_compile_definitions(tst_backdrop_measure PRIVATE
    LUMEN_BACKDROP_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/backdrops")
target_include_directories(tst_backdrop_measure PRIVATE support)
target_link_libraries(tst_backdrop_measure PRIVATE Qt6::Quick)
lumen_uses_gpu_probe(tst_backdrop_measure)
# Video is drawn through Qt RHI only: the video case runs again with it (and
# skips where it cannot draw). The rest keeps the software renderer (RHI with
# the offscreen platform has crashed in-process on macOS).
add_test(NAME tst_backdrop_measure_video COMMAND tst_backdrop_measure videoBehindTheWords)
set_tests_properties(tst_backdrop_measure_video PROPERTIES ENVIRONMENT "${lumen_gpu_test_env}" TIMEOUT 120)

lumen_add_test(tst_glass tst_glass.cpp operatorharness.h support/gpuprobe.h)
target_link_libraries(tst_glass PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_glass PRIVATE LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_glass bibles)
lumen_uses_gpu_probe(tst_glass)
set_tests_properties(tst_glass PROPERTIES ENVIRONMENT "${lumen_gpu_test_env}" TIMEOUT 180)
# Sending a slide live stays under 50 ms with glass on.
add_test(NAME tst_send_live_latency_glass COMMAND tst_send_live_latency)
set_tests_properties(tst_send_live_latency_glass PROPERTIES
    ENVIRONMENT "${lumen_gpu_test_env};LUMEN_TEST_GLASS=1;LUMEN_REDUCE_TRANSPARENCY=0" TIMEOUT 60)

# Moving pictures on the real output (real lumen-render, frames compared over
# time): every file kind, background switching, loops, trims, GIFs, the Live
# frame, broken files. Video is only drawn by a GPU renderer (Qt RHI), so these
# skip where there is none (support/gpuprobe.h). The soak (a minute) is its own entry: `ctest -LE soak`
# leaves it out.
lumen_add_test(tst_video_output tst_video_output.cpp operatorharness.h support/gpuprobe.h)
target_link_libraries(tst_video_output PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_video_output PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_video_output lumen-render)
lumen_uses_gpu_probe(tst_video_output)
set_tests_properties(tst_video_output PROPERTIES ENVIRONMENT "${lumen_gpu_test_env}" TIMEOUT 400)
add_test(NAME tst_video_output_soak COMMAND tst_video_output backgroundLoopSoak)
set_tests_properties(tst_video_output_soak PROPERTIES
    ENVIRONMENT "${lumen_gpu_test_env};LUMEN_VIDEO_SOAK=1" TIMEOUT 240 LABELS "soak;timing")

# A church-sized library (1,200 songs): the search keeps up with typing and
# the song list makes rows only for what is on screen (Windows optimisation).
lumen_add_test(tst_library_scale tst_library_scale.cpp operatorharness.h)
target_link_libraries(tst_library_scale PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_library_scale PROPERTIES TIMEOUT 180)

# A picture dragged onto a song, on the real output (real lumen-render).
lumen_add_test(tst_song_background_output tst_song_background_output.cpp operatorharness.h)
target_link_libraries(tst_song_background_output PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_song_background_output PRIVATE
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_song_background_output lumen-render)

# The feature audit (2026-12-03): an operator's set-up survives a restart.
lumen_add_test(tst_feature_audit tst_feature_audit.cpp operatorharness.h rendercheck.h)
target_link_libraries(tst_feature_audit PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_feature_audit PRIVATE
    LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}"
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_feature_audit lumen-render bibles)
set_tests_properties(tst_feature_audit PROPERTIES TIMEOUT 120)

# The second feature audit (2026-12-07): Move & resize, plan templates, run
# sheet, scripture emphasis and the transitions menu, as an operator uses them.
lumen_add_test(tst_audit2 tst_audit2.cpp operatorharness.h)
target_link_libraries(tst_audit2 PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_audit2 PRIVATE
    LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}"
    LUMEN_RENDER_PATH="$<TARGET_FILE:lumen-render>"
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
add_dependencies(tst_audit2 lumen-render bibles)
set_tests_properties(tst_audit2 PROPERTIES TIMEOUT 120)

# Projector control over PJLink (a fake projector on localhost) and the alert
# queue (0.3.3).
lumen_add_test(tst_pjlink tst_pjlink.cpp operatorharness.h)
target_link_libraries(tst_pjlink PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest Qt6::Network)
target_compile_definitions(tst_pjlink PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_pjlink PROPERTIES TIMEOUT 120)

# More song formats (0.3.3 #8): OpenSong, SongSelect, SongBeamer, ZionWorx,
# VideoPsalm, Words of Worship.
lumen_add_test(tst_song_formats tst_song_formats.cpp)
target_link_libraries(tst_song_formats PRIVATE Lumen::Songs)
target_compile_definitions(tst_song_formats PRIVATE LUMEN_IMPORT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/import")

# The audio player (0.4): playlists, play order and fade timing, no sound device.
lumen_add_test(tst_audio_player tst_audio_player.cpp operatorharness.h)
target_link_libraries(tst_audio_player PRIVATE lumen_ui lumen_uiplugin lumen_render_lib Lumen::Operator lumen_test_support Qt6::Gui Qt6::Sql Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_audio_player PROPERTIES TIMEOUT 120)

# UI consistency pass: every popover opens, fits, has the standard header; the
# toolbar fits at 1024 with one Clear menu.
lumen_add_test(tst_ui_consistency tst_ui_consistency.cpp operatorharness.h)
target_link_libraries(tst_ui_consistency PRIVATE lumen_ui lumen_uiplugin lumen_render_lib Lumen::Operator lumen_test_support Qt6::Gui Qt6::Sql Qt6::Quick Qt6::QuickTest)
set_tests_properties(tst_ui_consistency PROPERTIES TIMEOUT 180)

# The pre-service check (Plan menu): outputs, files, fonts, slides, disk,
# backup and render process, and its popover.
lumen_add_test(tst_preservice tst_preservice.cpp operatorharness.h)
target_link_libraries(tst_preservice PRIVATE lumen_ui lumen_uiplugin lumen_render_lib Lumen::Operator lumen_test_support Qt6::Gui Qt6::Sql Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_preservice PRIVATE LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media")
set_tests_properties(tst_preservice PROPERTIES TIMEOUT 120)

# Right-click menus (the Menu key, Shift+F10) on every list and grid.
lumen_add_test(tst_context_menus tst_context_menus.cpp operatorharness.h)
target_link_libraries(tst_context_menus PRIVATE lumen_ui lumen_uiplugin lumen_render_lib Lumen::Operator lumen_test_support Qt6::Gui Qt6::Sql Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_context_menus PRIVATE
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media"
    LUMEN_DECKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/decks"
    LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_context_menus bibles)
set_tests_properties(tst_context_menus PROPERTIES TIMEOUT 180)

# The window's fixes from the 2026-12-25 layout audit (small windows, long
# translations, popovers).
lumen_add_test(tst_layout_audit tst_layout_audit.cpp operatorharness.h)
target_link_libraries(tst_layout_audit PRIVATE lumen_ui lumen_uiplugin Lumen::Operator lumen_test_support Qt6::Quick Qt6::QuickTest)
target_compile_definitions(tst_layout_audit PRIVATE
    LUMEN_MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/media"
    LUMEN_BIBLES_DB="${LUMEN_BIBLES_DB}")
add_dependencies(tst_layout_audit bibles)
set_tests_properties(tst_layout_audit PROPERTIES TIMEOUT 180)

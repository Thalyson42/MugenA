# Host tests of the expanded simul rules (phase P16): the pure code of src/simul_layout.h that the engine itself uses.
#   cmake -S tests/simul -B build/simul-tests && cmake --build build/simul-tests && ctest --test-dir build/simul-tests --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(mugen_simul_tests C)
set(CMAKE_C_STANDARD 11)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
add_executable(simul_tests test_simul.c)
target_include_directories(simul_tests PRIVATE "${ROOT}/src")
target_compile_options(simul_tests PRIVATE -ffp-contract=off -fsigned-char -fno-strict-aliasing -Wall -Werror)
target_link_libraries(simul_tests PRIVATE m)
enable_testing()
add_test(NAME simul_tests COMMAND simul_tests)

# Real engine code (src/playerrel.c unchanged) over in-memory Player/GameVars objects.
add_executable(options_tests test_options.c "${ROOT}/src/options_ext.c")
target_include_directories(options_tests PRIVATE "${ROOT}/src")
target_compile_options(options_tests PRIVATE -Wall -Werror)
add_test(NAME options_tests COMMAND options_tests)
set(OPTIONS_GLUE "${ROOT}/src/options_ext.c" "${CMAKE_CURRENT_SOURCE_DIR}/options_stubs.c")

# Beat 'em up mode (src/beu): the engine files below call its hooks.
set(BEU_SRC "${ROOT}/src/beu/beu.c" "${ROOT}/src/beu/beu_diag.c" "${ROOT}/src/beu/beu_ini.c" "${ROOT}/src/beu/beu_depth.c"
    "${ROOT}/src/beu/beu_engine.c" "${ROOT}/src/beu/beu_pack.c" "${ROOT}/src/beu/beu_expr.c" "${ROOT}/src/beu/beu_level.c"
    "${ROOT}/src/beu/beu_director.c" "${ROOT}/src/beu/beu_run.c"
    "${ROOT}/src/beu/beu_enemy.c" "${ROOT}/src/beu/beu_ai.c" "${ROOT}/src/beu/beu_pool.c" "${ROOT}/src/beu/beu_actor.c"
    "${ROOT}/src/beu/beu_item.c" "${ROOT}/src/beu/beu_world.c" "${ROOT}/src/beu/beu_flow.c"
    "${ROOT}/src/beu/beu_io.c" "${ROOT}/src/beu/beu_state.c")

add_executable(beu_engine_tests test_beu_engine.c ${BEU_SRC})
add_executable(beu_run_tests test_beu_run.c beu_stubs.c ${BEU_SRC})
add_executable(beu_actor_tests test_beu_actor.c beu_stubs.c ${BEU_SRC})
target_compile_options(beu_actor_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(beu_actor_tests PRIVATE -Wl,--gc-sections)
target_link_libraries(beu_actor_tests PRIVATE m)
add_test(NAME beu_actor_tests COMMAND beu_actor_tests)
add_executable(beu_state_tests test_beu_state.c beu_stubs.c ${BEU_SRC})
target_compile_options(beu_state_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(beu_state_tests PRIVATE -Wl,--gc-sections)
target_link_libraries(beu_state_tests PRIVATE m)
add_test(NAME beu_state_tests COMMAND beu_state_tests)
# The sample pack played end to end (needs the pack made by tools/beu/make_sample_pack.py: see the test fixtures below).
add_executable(beu_sample_tests test_beu_sample.c beu_stubs.c ${BEU_SRC})
target_compile_options(beu_sample_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(beu_sample_tests PRIVATE -Wl,--gc-sections)
target_link_libraries(beu_sample_tests PRIVATE m)
add_executable(beu_world_tests test_beu_world.c beu_stubs.c ${BEU_SRC})
target_compile_options(beu_world_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(beu_world_tests PRIVATE -Wl,--gc-sections)
target_link_libraries(beu_world_tests PRIVATE m)
add_test(NAME beu_world_tests COMMAND beu_world_tests)
target_compile_options(beu_engine_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(beu_engine_tests PRIVATE -Wl,--gc-sections)
target_link_libraries(beu_engine_tests PRIVATE m)
add_test(NAME beu_engine_tests COMMAND beu_engine_tests)
target_compile_options(beu_run_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(beu_run_tests PRIVATE -Wl,--gc-sections)
target_link_libraries(beu_run_tests PRIVATE m)
add_test(NAME beu_run_tests COMMAND beu_run_tests)

# The real state parser over data/MugenA/beu_common.cns.
add_executable(cns_tests test_cns.c "${ROOT}/src/statedef.c" "${ROOT}/src/expr.c" "${ROOT}/src/trigger.c" "${ROOT}/src/sctrl.c"
    "${ROOT}/src/ini.c" "${ROOT}/src/util.c" "${ROOT}/src/stream.c" "${ROOT}/src/file.c" "${ROOT}/src/keyedarray.c"
    "${ROOT}/src/cnsparse.c" "${ROOT}/src/platform/platform_posix.c" "${ROOT}/src/platform/platform_path.c"
    "${ROOT}/src/error.c" "${ROOT}/src/globals.c" "${ROOT}/src/anim.c" ${BEU_SRC})
target_compile_options(cns_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(cns_tests PRIVATE -Wl,--gc-sections)
add_test(NAME cns_tests COMMAND cns_tests)
set_tests_properties(cns_tests PROPERTIES WORKING_DIRECTORY "${ROOT}/data/MugenA")

add_executable(engine_tests test_engine.c "${ROOT}/src/playerrel.c")
# Selection integration with in-memory INI data and the real engine's script, palette and input paths.
add_executable(motif_tests test_motif.c "${ROOT}/src/system.c" "${ROOT}/src/select.c" "${ROOT}/src/ini.c" "${ROOT}/src/util.c"
    "${ROOT}/src/motif_ui.c" "${ROOT}/src/stream.c" "${ROOT}/src/config.c" "${ROOT}/src/file.c"
    "${ROOT}/src/explod.c" "${ROOT}/src/sctrl.c" "${ROOT}/src/playerstate.c" ${BEU_SRC})
target_compile_options(motif_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(motif_tests PRIVATE -Wl,--gc-sections
    -Wl,--wrap=Sound_PlaySystem,--wrap=Precache_QueueChar,--wrap=Precache_Start,--wrap=Input_InitPads,--wrap=Input_Remap)
add_test(NAME motif_tests COMMAND motif_tests)
set_tests_properties(motif_tests PROPERTIES WORKING_DIRECTORY "${ROOT}/data/MugenA")

add_executable(pause_tests test_pause.c "${ROOT}/src/pausemenu.c" "${ROOT}/src/title.c"
    "${ROOT}/src/gameflow.c" "${ROOT}/src/events.c" "${ROOT}/src/keyboard.c" "${ROOT}/src/playerinput.c" "${ROOT}/src/cmdinput.c")
target_compile_options(pause_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(pause_tests PRIVATE -Wl,--gc-sections)
add_test(NAME pause_tests COMMAND pause_tests)

add_executable(screen_format_tests test_screen_format.c "${ROOT}/src/matchload.c"
    "${ROOT}/src/versus.c" "${ROOT}/src/result.c" "${ROOT}/src/gameflow.c" "${ROOT}/src/camera.c" "${ROOT}/src/keyedarray.c" "${ROOT}/src/render/render_scale.c" ${BEU_SRC})
target_compile_options(screen_format_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(screen_format_tests PRIVATE -Wl,--gc-sections)
add_test(NAME screen_format_tests COMMAND screen_format_tests)

add_executable(lobby_view_tests test_lobby_view.c "${ROOT}/src/lobby_view.c" "${ROOT}/src/net_lobby.c")
target_compile_options(lobby_view_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(lobby_view_tests PRIVATE -Wl,--gc-sections)
add_test(NAME lobby_view_tests COMMAND lobby_view_tests)

add_executable(online_state_tests test_online_state.c
    "${ROOT}/src/bg.c" "${ROOT}/src/keyedarray.c" "${ROOT}/src/model.c"
    "${ROOT}/src/explod.c" "${ROOT}/src/console.c" "${ROOT}/src/events.c" "${ROOT}/src/playerinput.c" "${ROOT}/src/online_state.c" "${ROOT}/src/rollback.c" "${ROOT}/src/render/render_scale.c")
# model.c includes embedded shaders even when this test only calls CPU playback.
set(state_shader_dir "${CMAKE_CURRENT_BINARY_DIR}/state-shaders")
file(MAKE_DIRECTORY "${state_shader_dir}")
foreach(shader model.vert model.frag shadow.vert shadow.frag env.vert env_panorama.frag env_filter.frag)
    string(REPLACE "." "_" shader_var "g_shader_${shader}")
    set(shader_out "${state_shader_dir}/${shader}.h")
    add_custom_command(OUTPUT "${shader_out}"
        COMMAND "${CMAKE_COMMAND}" -DIN=${ROOT}/src/shaders/${shader} -DOUT=${shader_out}
            -DNAME=${shader_var} -P "${ROOT}/cmake/EmbedShader.cmake"
        DEPENDS "${ROOT}/src/shaders/${shader}" "${ROOT}/cmake/EmbedShader.cmake" VERBATIM)
    target_sources(online_state_tests PRIVATE "${shader_out}")
endforeach()
target_include_directories(online_state_tests PRIVATE "${state_shader_dir}")
target_compile_options(online_state_tests PRIVATE -ffunction-sections -fdata-sections)
target_link_options(online_state_tests PRIVATE -Wl,--gc-sections
    -Wl,--wrap=BgElem_DrawParallaxSoft,--wrap=BgElem_DrawParallaxSoftMasked)
add_test(NAME online_state_tests COMMAND online_state_tests)

target_sources(motif_tests PRIVATE ${OPTIONS_GLUE})
target_sources(pause_tests PRIVATE ${OPTIONS_GLUE})
target_sources(screen_format_tests PRIVATE ${OPTIONS_GLUE})
foreach(test beu_engine_tests beu_sample_tests beu_state_tests beu_run_tests beu_actor_tests beu_world_tests cns_tests engine_tests motif_tests pause_tests screen_format_tests online_state_tests lobby_view_tests)
    target_include_directories(${test} PRIVATE "${ROOT}/src" "${ROOT}/src/platform/stubs" "${ROOT}/src/platform/stubs/SDL_ext"
        "${ROOT}/third_party/glew-1.5.4/include" "${ROOT}/third_party/sdl12-compat/include/SDL" "${ROOT}/third_party/lua-5.1.4/src"
        "${ROOT}/third_party/libpng-1.2.38" "${ROOT}/third_party/minizip-0.15" "${ROOT}/third_party/cgltf-1.14" "${ROOT}/third_party/stb")
    target_compile_definitions(${test} PRIVATE MUGEN_PLATFORM_ANDROID=1)
    # title.c's Android video backend requires JNI, unavailable in these host tests.
    if(NOT "${test}" STREQUAL "pause_tests")
        target_compile_definitions(${test} PRIVATE __ANDROID__=1)
    endif()
    target_compile_options(${test} PRIVATE -fsigned-char -fno-strict-aliasing -w)
    target_link_libraries(${test} PRIVATE m)
endforeach()
add_test(NAME engine_tests COMMAND engine_tests)

# Generate the sample pack once, then run the tests that read it.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    set(SAMPLE_GAME "${CMAKE_CURRENT_BINARY_DIR}/sample-game")
    add_test(NAME sample_pack_generate COMMAND ${Python3_EXECUTABLE} "${ROOT}/tools/beu/make_sample_pack.py" "${SAMPLE_GAME}")
    add_test(NAME sample_pack_check COMMAND ${Python3_EXECUTABLE} "${ROOT}/tools/beu/check_sample_pack.py" "${SAMPLE_GAME}")
    add_test(NAME beu_sample_tests COMMAND beu_sample_tests "${SAMPLE_GAME}")
    add_test(NAME cns_sample_tests COMMAND cns_tests beu_common.cns "${SAMPLE_GAME}/beatemup/sample")
    set_tests_properties(sample_pack_generate PROPERTIES FIXTURES_SETUP sample_pack)
    set_tests_properties(sample_pack_check beu_sample_tests cns_sample_tests PROPERTIES FIXTURES_REQUIRED sample_pack)
    set_tests_properties(cns_sample_tests PROPERTIES WORKING_DIRECTORY "${ROOT}/data/MugenA")
endif()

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
add_executable(engine_tests test_engine.c "${ROOT}/src/playerrel.c")
target_include_directories(engine_tests PRIVATE "${ROOT}/src" "${ROOT}/src/platform/stubs" "${ROOT}/src/platform/stubs/SDL_ext"
    "${ROOT}/third_party/glew-1.5.4/include" "${ROOT}/third_party/sdl12-compat/include/SDL" "${ROOT}/third_party/lua-5.1.4/src"
    "${ROOT}/third_party/libpng-1.2.38" "${ROOT}/third_party/minizip-0.15" "${ROOT}/third_party/cgltf-1.14" "${ROOT}/third_party/stb")
target_compile_definitions(engine_tests PRIVATE MUGEN_PLATFORM_ANDROID=1 __ANDROID__=1)
target_compile_options(engine_tests PRIVATE -fsigned-char -fno-strict-aliasing -w)
target_link_libraries(engine_tests PRIVATE m)
add_test(NAME engine_tests COMMAND engine_tests)

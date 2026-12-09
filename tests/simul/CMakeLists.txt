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

# Host tests of the beat 'em up mode (src/beu): content readers and validator.
#   cmake -S tests/beu -B build/beu-tests -G Ninja && cmake --build build/beu-tests && ctest --test-dir build/beu-tests --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(mugen_beu_tests C)
set(CMAKE_C_STANDARD 11)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
add_library(beu_core STATIC "${ROOT}/src/beu/beu.c" "${ROOT}/src/beu/beu_diag.c" "${ROOT}/src/beu/beu_ini.c"
    "${ROOT}/src/beu/beu_pack.c" "${ROOT}/src/beu/beu_fs_stdio.c")
target_include_directories(beu_core PUBLIC "${ROOT}/src/beu")
target_compile_options(beu_core PRIVATE -Wall -Wextra -Werror)
add_executable(beu_tests test_beu.c)
target_link_libraries(beu_tests PRIVATE beu_core)
target_compile_options(beu_tests PRIVATE -Wall -Wextra -Werror)
add_executable(beu_validate "${ROOT}/tools/beu/beu_validate.c")
target_link_libraries(beu_validate PRIVATE beu_core)
target_compile_options(beu_validate PRIVATE -Wall -Wextra -Werror)
enable_testing()
add_test(NAME beu_tests COMMAND beu_tests)

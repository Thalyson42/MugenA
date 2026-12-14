# Host tests of the rollback core and of the netplay protocol (no engine, no SDK):
#   cmake -S tests/rollback -B build/rollback-tests && cmake --build build/rollback-tests && ctest --test-dir build/rollback-tests --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(mugen_rollback_tests C)
set(CMAKE_C_STANDARD 11)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
add_library(rb_core STATIC "${ROOT}/src/rollback.c")
target_include_directories(rb_core PUBLIC "${ROOT}/src")
add_executable(rollback_tests test_rollback.c toysim.c)
target_link_libraries(rollback_tests PRIVATE rb_core)
target_compile_options(rollback_tests PRIVATE -Wall -Wextra -Werror -ffp-contract=off -fsigned-char)
enable_testing()
add_test(NAME rollback_tests COMMAND rollback_tests)

# Tests for the log library. A standalone project, so the library's own
# CMakeLists.txt stays as it is for projects that bundle it:
#
#   cmake -S tests -B build && cmake --build build && ctest --test-dir build
#
# Add sanitizers with e.g. -DCMAKE_C_FLAGS="-fsanitize=address,undefined".

cmake_minimum_required(VERSION 3.10)
project(log-tests C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_EXTENSIONS ON)
string(APPEND CMAKE_C_FLAGS " -g -Wall -Wextra -Werror")

# Retry a failed roll after 1 second instead of 10, to keep the tests fast
add_compile_definitions(LOG_ROLL_RETRY_INTERVAL=1)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/.. log)

enable_testing()

foreach(name roll_count errno path reopen backoff stress compat)
    add_executable(test_${name} test_${name}.c)
    target_include_directories(test_${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
    target_link_libraries(test_${name} log)
    add_test(NAME ${name} COMMAND test_${name})
endforeach()

target_link_options(test_backoff PRIVATE -Wl,--wrap=opendir)
set_tests_properties(stress PROPERTIES TIMEOUT 120)

cmake_minimum_required(VERSION 3.31)
project(zule_trace_example LANGUAGES C)

# A run captured by the trace module and written out for the host tools. The
# target, a directory under targets/, selects the port; each preset builds for
# one target.
set(EXAMPLE_TARGET "" CACHE STRING "Target: a directory under targets/")
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/targets/${EXAMPLE_TARGET}/target.cmake")
    message(FATAL_ERROR "Set EXAMPLE_TARGET to a directory under ${CMAKE_CURRENT_SOURCE_DIR}/targets")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/targets/${EXAMPLE_TARGET}/target.cmake")

set(ZULE_USER_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config")
add_subdirectory(../../zule zule)

add_executable(zule_trace main.c)
set_target_properties(zule_trace PROPERTIES C_EXTENSIONS OFF)
# trace_sink.h, which each target's trace_sink.c implements from its own
# directory.
target_include_directories(zule_trace PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zule_trace PRIVATE zule::zule)
zule_add_schedule(zule_trace SCHEDULE config/schedule.json)
# A target that needs its own sources or options defines this function.
if(COMMAND example_target_configure)
    example_target_configure(zule_trace)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zule_trace PRIVATE -Wall -Wextra -Wpedantic)
endif()

cmake_minimum_required(VERSION 3.31)
project(zule_posix_port_tests LANGUAGES C)

# The POSIX port's tests, on the host; see TESTING.md. A project of its own,
# like every other test build: the port it tests is the port it selects, and
# nothing else here depends on which port a build chose.
#
# Two levels: component/, the port alone against the port contract, which starts
# no scheduler, and integration/, the core on that port, with a schedule
# generated as an application's would be.
set(ZULE_PORT posix)
enable_testing()
add_subdirectory(../../.. zule)

find_package(Threads REQUIRED)
get_target_property(zule_posix_port_sources zule_port_posix SOURCES)

add_executable(zule_posix_tests component/zule_port_test.c ${zule_posix_port_sources})
target_include_directories(zule_posix_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(zule_posix_tests PRIVATE _POSIX_C_SOURCE=200809L ZULE_CONFIG_TIMEBASE=1)
target_link_libraries(zule_posix_tests PRIVATE zule_port_api Threads::Threads zule_warnings)
add_test(NAME zule_posix COMMAND zule_posix_tests)
set_tests_properties(zule_posix PROPERTIES TIMEOUT 10)

# The core on this port: the library, the port it selected, and a schedule
# generated from JSON, linked the way an application links them.
add_executable(zule_posix_scheduler_tests integration/zule_scheduler_test.c)
zule_add_schedule(zule_posix_scheduler_tests SCHEDULE integration/schedule.json)
target_link_libraries(zule_posix_scheduler_tests PRIVATE zule::zule zule_warnings)
add_test(NAME zule_posix_scheduler COMMAND zule_posix_scheduler_tests)
set_tests_properties(zule_posix_scheduler PROPERTIES TIMEOUT 10)

# Test a private build of the port sources with the optional timebase enabled,
# independently of the shared configuration. Added by a test project rather
# than by the port, so what it needs it finds for itself: the port's sources
# from its target, and the threads the host provides.
find_package(Threads REQUIRED)
get_target_property(zule_posix_port_sources zule_port_posix SOURCES)

add_executable(zule_posix_tests zule_port_test.c ${zule_posix_port_sources})
target_include_directories(zule_posix_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(zule_posix_tests PRIVATE _POSIX_C_SOURCE=200809L ZULE_CONFIG_TIMEBASE=1)
target_link_libraries(zule_posix_tests PRIVATE zule_port_api Threads::Threads zule_warnings)
add_test(NAME zule_posix COMMAND zule_posix_tests)
set_tests_properties(zule_posix PROPERTIES TIMEOUT 10)

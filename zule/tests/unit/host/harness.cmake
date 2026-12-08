# The host half of the unit tests: what a test configuration and a test are
# when they build and run on the build machine. The target build defines the
# same two functions its own way, for programs run in an emulator; see
# ../qemu/harness.cmake. What the two share is the list of tests, in
# ../unit_tests.cmake, so neither can run a different set from the other.

# zule_add_test_config(<config> [<definition>...])
#
# Build Zule's sources from zule/zule_sources.txt, with the test port, into a
# static library for one test configuration's settings. Tests link only the
# objects they use, so every test can link a complete library. The definitions
# are public, so a test compiles with the same settings as its configuration.
function(zule_add_test_config name)
    # The deterministic test port, which every configuration builds against,
    # independently of the selected runtime port's types and threading. It sits
    # in tests/unit, beside the list of tests that both builds share, since the
    # unit tests are the only thing that uses it. The path is taken from this
    # file's own directory, which is where the function is defined, whoever
    # calls it.
    set(port_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../port")
    add_library(${name} STATIC ${ZULE_SOURCES} "${port_dir}/zule_port.c")
    target_include_directories(${name} PUBLIC "${port_dir}")
    target_compile_definitions(${name} PUBLIC ${ARGN})
    target_link_libraries(${name} PUBLIC zule_port_api zule_internal PRIVATE zule_warnings)
endfunction()

# zule_add_test(<name> <source> <config>)
#
# Add the test <name>, run by the executable <name>_tests built from <source> and
# linked to a test configuration from zule_add_test_config(). <source> is
# relative to ZULE_TEST_SOURCE_DIR, which each list of tests sets to its own
# directory.
function(zule_add_test name source config)
    add_executable(${name}_tests "${ZULE_TEST_SOURCE_DIR}/${source}")
    target_link_libraries(${name}_tests PRIVATE ${config} zule_warnings)
    add_test(NAME ${name} COMMAND ${name}_tests)
    set_tests_properties(${name} PROPERTIES TIMEOUT 10)
endfunction()

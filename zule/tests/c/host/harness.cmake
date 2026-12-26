# The host half of the C tests: what a test configuration and a test are
# when they build and run on the build machine. The target build defines the
# same two functions its own way, for programs run in an emulator; see
# ../qemu/harness.cmake. What the two share is the list of tests, in
# ../tests.cmake, so neither can run a different set from the other.

# zule_add_test_config(<config> [<definition>...])
#
# Build Zule's sources from zule/zule_sources.txt, with the test port, into a
# static library for one test configuration's settings. Tests link only the
# objects they use, so every test can link a complete library. The definitions
# are public, so a test compiles with the same settings as its configuration.
function(zule_add_test_config name)
    # The deterministic test port, which every configuration builds against,
    # independently of the selected runtime port's types and threading. It sits
    # in tests/c, beside the list of tests that both builds share, since these
    # tests are the only thing that uses it. The path is taken from this
    # file's own directory, which is where the function is defined, whoever
    # calls it.
    set(tests_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")
    set(port_dir "${tests_dir}/port")
    add_library(${name} STATIC ${ZULE_SOURCES} "${port_dir}/zule_port.c")
    target_include_directories(${name} PUBLIC "${port_dir}" "${tests_dir}")
    target_compile_definitions(${name} PUBLIC ${ARGN})
    target_link_libraries(${name} PUBLIC zule_port_api zule_internal PRIVATE zule_warnings)
endfunction()

# zule_add_test(<name> <source> <config> [CASES <case>...] [INCLUDES <dir>...])
#
# Add the test <name>, run by the executable <name>_tests built from <source> and
# linked to a test configuration from zule_add_test_config(). <source> is
# relative to ZULE_TEST_SOURCE_DIR, which each list of tests sets to its own
# directory.
#
# INCLUDES names directories the test includes headers from, beyond the ones
# its configuration carries. A component test of a module needs the module's own
# directory, where the interface the core calls it through lives.
#
# CASES names the test cases the program defines, which it selects by name on
# its command line; see ../zule_test_cases.h. Each becomes a test of its own,
# <name>.<case>, so a failure names the behaviour and runs in a process that no
# other case has touched. A program without cases is one test, as before.
function(zule_add_test name source config)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "" "CASES;INCLUDES")
    add_executable(${name}_tests "${ZULE_TEST_SOURCE_DIR}/${source}")
    target_link_libraries(${name}_tests PRIVATE ${config} zule_warnings)
    if(arg_INCLUDES)
        target_include_directories(${name}_tests PRIVATE ${arg_INCLUDES})
    endif()
    if(arg_CASES)
        foreach(case IN LISTS arg_CASES)
            add_test(NAME ${name}.${case} COMMAND ${name}_tests ${case})
            set_tests_properties(${name}.${case} PROPERTIES TIMEOUT 10)
        endforeach()
    else()
        add_test(NAME ${name} COMMAND ${name}_tests)
        set_tests_properties(${name} PROPERTIES TIMEOUT 10)
    endif()
endfunction()

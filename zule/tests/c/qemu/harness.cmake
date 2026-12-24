# The target half of the C tests: what a test configuration and a test are
# when they build for a target and run in an emulator. The host build defines
# the same two functions its own way, for programs that run on the build
# machine; see ../host/harness.cmake. What the two share is the list of tests,
# in ../tests.cmake, so neither can run a different set from the other.
#
# The board support this uses, zule_target_qemu_mps2_an385_executable() and
# zule_target_qemu_mps2_an385_add_test(), comes from the target.cmake the
# project includes; see ../../targets/qemu-mps2-an385/README.md.

# zule_add_test_config(<config> [<definition>...])
#
# As in the host build: Zule's sources, from ZULE_SOURCES, and the test port,
# built into a static library with one test configuration's settings. The
# definitions are public, so a test compiles with the same settings as its
# configuration.
function(zule_add_test_config name)
    # The deterministic test port, as in the host build, reached from this
    # file's own directory rather than from a variable, so the path holds
    # whoever calls the function.
    set(tests_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")
    set(port_dir "${tests_dir}/port")
    add_library(${name} STATIC ${ZULE_SOURCES} "${port_dir}/zule_port.c")
    target_include_directories(${name} PUBLIC "${port_dir}" "${tests_dir}")
    # ZULE_TEST_NO_ARGV: a program in the emulator is started with no command
    # line, so its main() takes no arguments; see ../zule_test_cases.h.
    target_compile_definitions(${name} PUBLIC ${ARGN} ZULE_TEST_NO_ARGV)
    target_link_libraries(${name} PUBLIC zule_port_api zule_internal PRIVATE zule_warnings)
endfunction()

# zule_add_test(<name> <source> <config> [CASES <case>...] [INCLUDES <dir>...])
#
# As in the host build, but each test is a program for the target, run in QEMU.
# <source> is relative to ZULE_TEST_SOURCE_DIR, which each list of tests sets to
# its own directory.
#
# INCLUDES names directories the test includes headers from, as in the host
# build.
#
# CASES is accepted and not used: nothing passes a case name to a program in the
# emulator, so it runs every case as one test. The names are the host build's
# to register.
function(zule_add_test name source config)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "" "CASES;INCLUDES")
    add_executable(${name}_tests "${ZULE_TEST_SOURCE_DIR}/${source}")
    target_link_libraries(${name}_tests PRIVATE ${config} zule_warnings)
    if(arg_INCLUDES)
        target_include_directories(${name}_tests PRIVATE ${arg_INCLUDES})
    endif()
    zule_target_qemu_mps2_an385_executable(${name}_tests)
    zule_target_qemu_mps2_an385_add_test(${name} ${name}_tests)
endfunction()

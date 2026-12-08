# The target half of the unit tests: what a test configuration and a test are
# when they build for a target and run in an emulator. The host build defines
# the same two functions its own way, for programs that run on the build
# machine; see ../host/harness.cmake. What the two share is the list of tests,
# in ../unit_tests.cmake, so neither can run a different set from the other.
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
    set(port_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../port")
    add_library(${name} STATIC ${ZULE_SOURCES} "${port_dir}/zule_port.c")
    target_include_directories(${name} PUBLIC "${port_dir}")
    target_compile_definitions(${name} PUBLIC ${ARGN})
    target_link_libraries(${name} PUBLIC zule_port_api zule_internal PRIVATE zule_warnings)
endfunction()

# zule_add_test(<name> <source> <config>)
#
# As in the host build, but each test is a program for the target, run in QEMU.
# <source> is relative to ZULE_TEST_SOURCE_DIR, which each list of tests sets to
# its own directory.
function(zule_add_test name source config)
    add_executable(${name}_tests "${ZULE_TEST_SOURCE_DIR}/${source}")
    target_link_libraries(${name}_tests PRIVATE ${config} zule_warnings)
    zule_target_qemu_mps2_an385_executable(${name}_tests)
    zule_target_qemu_mps2_an385_add_test(${name} ${name}_tests)
endfunction()

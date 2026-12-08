cmake_minimum_required(VERSION 3.31)
project(zule_cortex_m_port_host_tests LANGUAGES C)

# Host tests of the Cortex-M port's C; see TESTING.md. A project of its own,
# like every other test build.
#
# It selects the stub port, which it never links: these tests compile the
# Cortex-M port's own sources with the host compiler, against fake registers,
# and the library needs some port named before it will configure. Selecting
# cortex_m instead would try to build that port for the host, which is the one
# thing these tests exist to avoid.
set(ZULE_PORT stub)
enable_testing()
add_subdirectory(../../../.. zule)

set(zule_cortex_m_port_dir "${CMAKE_CURRENT_SOURCE_DIR}/../..")

# zule_add_cortex_m_port_test(<name> <definition>...)
function(zule_add_cortex_m_port_test name)
    add_executable(${name}_tests zule_port_cortex_m_test.c "${zule_cortex_m_port_dir}/zule_port.c")
    target_include_directories(${name}_tests PRIVATE "${zule_cortex_m_port_dir}")
    target_compile_definitions(${name}_tests PRIVATE ${ARGN})
    target_link_libraries(${name}_tests PRIVATE zule_port_api zule_warnings)
    add_test(NAME ${name} COMMAND ${name}_tests)
    set_tests_properties(${name} PROPERTIES TIMEOUT 10)
endfunction()

# The processor clock at 1 MHz, so a slot of n microseconds is n counts; and the
# reference clock at 1.5 MHz, where only even slots are whole counts.
zule_add_cortex_m_port_test(zule_cortex_m_port ZULE_PORT_CORTEX_M_SYSTICK_HZ=1000000U)
zule_add_cortex_m_port_test(zule_cortex_m_port_reference_clock
    ZULE_PORT_CORTEX_M_SYSTICK_HZ=1500000U ZULE_PORT_CORTEX_M_SYSTICK_USE_REFERENCE_CLOCK=1)
# The timebase, at the 1 MHz processor clock.
zule_add_cortex_m_port_test(zule_cortex_m_port_timebase
    ZULE_PORT_CORTEX_M_SYSTICK_HZ=1000000U ZULE_CONFIG_TIMEBASE=1)

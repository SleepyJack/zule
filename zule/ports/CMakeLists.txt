# What supplies zule::port, the target the core links against. The port is
# chosen with ZULE_PORT, except where an application supplies its own; see
# doc/port.md. This directory is always added, which is what lets the tests
# below be built even when ZULE_PORT names a different port.
if(TARGET zule::port OR ZULE_PORT STREQUAL "external")
    # The application defines zule::port, before or after adding Zule.
elseif(NOT ZULE_PORT STREQUAL "" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${ZULE_PORT}/CMakeLists.txt")
    add_subdirectory("${ZULE_PORT}")
else()
    message(FATAL_ERROR "Set ZULE_PORT to a directory under ${CMAKE_CURRENT_SOURCE_DIR}, "
                        "or to 'external' and define a zule::port target")
endif()

if(ZULE_BUILD_TESTS)
    # These compile the Cortex-M port's own sources against fake registers,
    # rather than linking whatever zule::port is, so they are worth building
    # even in a build that selected another port: the host test build selects
    # POSIX, and runs these too. A port's own directory would be the wrong
    # place for them, since it is read only when that port is the selected
    # one.
    add_subdirectory(cortex_m/tests/host cortex_m_port_tests)
endif()

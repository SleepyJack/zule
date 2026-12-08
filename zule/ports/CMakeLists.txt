# What supplies zule::port, the target the core links against. The port is
# chosen with ZULE_PORT, except where an application supplies its own; see
# doc/port.md. This directory is always added, so the port tests below are
# built whichever port is selected.
if(TARGET zule::port OR ZULE_PORT STREQUAL "external")
    # The application defines zule::port, before or after adding Zule.
elseif(NOT ZULE_PORT STREQUAL "" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${ZULE_PORT}/CMakeLists.txt")
    add_subdirectory("${ZULE_PORT}")
else()
    message(FATAL_ERROR "Set ZULE_PORT to a directory under ${CMAKE_CURRENT_SOURCE_DIR}, "
                        "or to 'external' and define a zule::port target")
endif()

if(ZULE_BUILD_TESTS)
    # A port's logic can be tested on the host whichever port is selected, since
    # these tests build its sources themselves against fake registers rather
    # than linking the port the application chose.
    add_subdirectory(cortex_m/tests/host cortex_m_port_tests)
endif()

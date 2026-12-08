# What supplies zule::port, the target the core links against. The port is
# chosen with ZULE_PORT, except where an application supplies its own; see
# doc/port.md. A port's tests are added by a test project, not from here; see
# zule/tests/CMakeLists.txt.
if(TARGET zule::port OR ZULE_PORT STREQUAL "external")
    # The application defines zule::port, before or after adding Zule.
elseif(NOT ZULE_PORT STREQUAL "" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${ZULE_PORT}/CMakeLists.txt")
    add_subdirectory("${ZULE_PORT}")
else()
    message(FATAL_ERROR "Set ZULE_PORT to a directory under ${CMAKE_CURRENT_SOURCE_DIR}, "
                        "or to 'external' and define a zule::port target")
endif()


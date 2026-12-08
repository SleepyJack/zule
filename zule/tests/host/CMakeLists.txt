cmake_minimum_required(VERSION 3.31)
project(zule_tests LANGUAGES C)

# Zule's unit tests and its ports' tests, on the host; see TESTING.md. A
# standalone project, like the target test projects, so that the library's own
# CMakeLists.txt defines the library and nothing else: every build in this
# repository adds Zule as a subdirectory, whether it is an application, an
# example, or a test.
#
# This directory is the host build alone. Each directory beside it is another
# build; what they share is in common/: the list of unit tests, the
# deterministic test port, and the board support a target build needs.
#
# Each area keeps its own tests and the list of them, in core/tests and
# modules/tests; ../common/unit_tests.cmake is what says the set exists, and the
# target build in tests/qemu includes the same file, so neither can run a
# different set from the other. This project supplies the host's half: a static
# library per configuration and a program per test; see harness.cmake.

# The POSIX port, because this build tests it: selecting it is what adds
# ports/posix, whose tests below read their sources from the target it defines,
# and it is what the library built here links. Not a cache entry, since this
# project is the POSIX one; the unit tests are unaffected either way, each
# building Zule against the deterministic test port in common/port.
set(ZULE_PORT posix)

# Before anything below adds a test, since a directory's add_test() is ignored
# unless testing was enabled above it by then.
enable_testing()

add_subdirectory(../.. zule)

# Zule's sources, for the library each test configuration builds with its own
# settings. They come from the target rather than from a variable: that
# variable belongs to the scope of the directory added above, which is a child
# of this one, so it does not reach here.
get_target_property(ZULE_SOURCES zule SOURCES)

include("${CMAKE_CURRENT_SOURCE_DIR}/harness.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/../common/unit_tests.cmake")

# The ports' tests. The POSIX port's run the real port, which this project
# selects above; the Cortex-M port's host tests compile that port's sources
# against fake registers, so they need neither the hardware nor
# ZULE_PORT=cortex_m.
add_subdirectory(../../ports/posix/tests posix_port_tests)
add_subdirectory(../../ports/cortex_m/tests/host cortex_m_port_tests)

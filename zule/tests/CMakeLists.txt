cmake_minimum_required(VERSION 3.31)
project(zule_tests LANGUAGES C)

# Zule's unit tests and its ports' tests, on the host; see TESTING.md. A
# standalone project, like the target test projects, so that the library's own
# CMakeLists.txt defines the library and nothing else: every build in this
# repository adds Zule as a subdirectory, whether it is an application, an
# example, or a test.
#
# Each area keeps its own tests and the list of them, in core/tests and
# modules/tests; unit_tests.cmake is what says the set exists, and the target
# build in core/tests/qemu includes the same file, so neither can run a
# different set from the other. This project supplies the host's half: a static
# library per configuration and a program per test; see harness.cmake.

# The port tests are the selected port's own, which the preset makes POSIX, and
# those a port keeps for the host whatever is selected; see ports/CMakeLists.txt.
set(ZULE_PORT posix CACHE STRING "Zule port")
set(ZULE_BUILD_TESTS ON CACHE BOOL "Build the core and port tests" FORCE)

# Before the ports are added, since a directory's add_test() is ignored unless
# testing was enabled above it by then: the ports add their own tests.
enable_testing()

add_subdirectory(.. zule)

# Zule's sources, for the library each test configuration builds with its own
# settings. They come from the target rather than from a variable: that
# variable belongs to the scope of the directory added above, which is a child
# of this one, so it does not reach here.
get_target_property(ZULE_SOURCES zule SOURCES)

include("${CMAKE_CURRENT_SOURCE_DIR}/harness.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/unit_tests.cmake")

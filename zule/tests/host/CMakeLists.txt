cmake_minimum_required(VERSION 3.31)
project(zule_tests LANGUAGES C)

# Zule's unit tests, on the host; see TESTING.md. A standalone project, like
# every other test build, so that the library's own CMakeLists.txt defines the
# library and nothing else: every build in this repository adds Zule as a
# subdirectory, whether it is an application, an example, or a test.
#
# The ports' tests are the ports' own projects, in each port's tests/.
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

# The stub port, which nothing here links: a test configuration builds Zule's
# sources against the deterministic test port in common/port, and the library
# needs some port named before it will configure. The target build selects the
# same for the same reason.
set(ZULE_PORT stub)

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


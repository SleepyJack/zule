cmake_minimum_required(VERSION 3.31)
project(zule_qemu_tests LANGUAGES C ASM)

# Zule's unit tests on a target, in QEMU; see TESTING.md. A standalone project,
# since it builds with the target's toolchain. The tests themselves are the same
# ones the host build in ../host runs, in the same configurations, from
# ../unit_tests.cmake, against the same deterministic test port in ../port, so
# this shows Zule behaves the same with the target's compiler, type sizes, and
# arithmetic. This project supplies the target's half: a static library per
# configuration and a program per test, run in an emulator; see harness.cmake.

# Zule's targets and settings. The tests use their own test port, so the
# selected port only satisfies Zule's build; it is never linked into a test.
set(ZULE_PORT stub CACHE STRING "Zule port")
set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
add_subdirectory(../../.. zule)
include(../../targets/qemu-mps2-an385/target.cmake)
# Zule's sources, for the library each test configuration builds with its own
# settings. They come from the target rather than from a variable, which would
# belong to the scope of the directory added above, a child of this one.
get_target_property(ZULE_SOURCES zule SOURCES)

# Before anything below adds a test, since a directory's add_test() is ignored
# unless testing was enabled above it by then.
enable_testing()

include("${CMAKE_CURRENT_SOURCE_DIR}/harness.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/../unit_tests.cmake")

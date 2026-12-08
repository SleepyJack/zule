# Zule's unit tests on the host. Each area keeps its own tests and the list of
# them, in core/tests and modules/tests; unit_tests.cmake is what says the set
# exists, and both this build and the target build in core/tests/qemu include
# it, so neither can run a different set from the other.
#
# This directory supplies the host's half: a static library per configuration
# and a program per test. See harness.cmake.
include("${CMAKE_CURRENT_SOURCE_DIR}/harness.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/unit_tests.cmake")

# Every unit test Zule has, as one list: the core's and the modules'. The host
# build adds each area's tests from that area, so that each owns its own; a
# target build runs them all in one project, which includes this file rather
# than reaching into both areas itself.
#
# The includer defines zule_add_test_config() and zule_add_test(); see
# harness.cmake for what they promise.
include("${CMAKE_CURRENT_LIST_DIR}/../core/tests/tests.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../modules/tests/tests.cmake")

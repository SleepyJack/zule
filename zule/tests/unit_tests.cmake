# Every unit test Zule has, as one list: the core's and the modules'. Each area
# keeps its own tests and lists them in its own tests.cmake; this file is what
# says which lists there are.
#
# Both builds include this one file — the host build from CMakeLists.txt here,
# and the target build from core/tests/qemu — so that neither can run a
# different set of tests from the other. The includer defines
# zule_add_test_config() and zule_add_test(); see harness.cmake for what they
# promise.
include("${CMAKE_CURRENT_LIST_DIR}/../core/tests/tests.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../modules/tests/tests.cmake")

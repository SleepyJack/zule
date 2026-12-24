# Every C test Zule has that builds against the test port, as one list: the
# core's unit and component tests, and the modules' integration tests. Each area
# keeps its own tests and lists them in its own tests.cmake; this file is what
# says which lists there are. The ports' tests are not here: each port's tests
# are a project of its own, in that port's tests/.
#
# Both builds include this one file — host/ and qemu/ beside it — so that
# neither can run a different set of tests from the other. The includer defines
# zule_add_test_config() and zule_add_test(), its own way; see host/ for one of
# them.
include("${CMAKE_CURRENT_LIST_DIR}/../../core/tests/tests.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../modules/tests/tests.cmake")

# The modules' test configurations and the tests in each, shared by every build
# of them: on the host, from CMakeLists.txt here, and on targets, which build
# every area's tests in one project; see zule/tests/c/tests.cmake. The
# includer defines zule_add_test_config(<config> [<definition>...]) and
# zule_add_test(<name> <source> <config>); each build has them in its own
# harness.cmake, under zule/tests/c/.
#
# A module's tests enable that module, so each configuration here names one.
# They sit under integration/: each runs the scheduler and checks what the
# module made of the core's events, so the core and the module are exercised
# together. See TESTING.md for what each level covers.
set(ZULE_TEST_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}")

# The tick timing module, alone and with the core tick timing check.
zule_add_test_config(zule_test_config_tick_timing
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_MODULE_TICK_TIMING=1)
zule_add_test(zule_tick_timing integration/zule_tick_timing_test.c zule_test_config_tick_timing)
zule_add_test_config(zule_test_config_tick_timing_check
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_MODULE_TICK_TIMING=1
    ZULE_CONFIG_TICK_CHECK=1
    ZULE_CONFIG_TICK_TOLERANCE_US=10)
zule_add_test(zule_tick_timing_check integration/zule_tick_timing_test.c
    zule_test_config_tick_timing_check)

# The trace module: the events it records by default, in a ring of eight, and
# every event in a ring of five, which wraps within a cycle and is not a power
# of two, since the ring wraps by comparing rather than by masking.
zule_add_test_config(zule_test_config_trace
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_MODULE_TRACE=1
    ZULE_CONFIG_TRACE_EVENTS=8)
zule_add_test(zule_trace integration/zule_trace_test.c zule_test_config_trace)
zule_add_test_config(zule_test_config_trace_all
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_MODULE_TRACE=1
    ZULE_CONFIG_TRACE_EVENTS=5
    ZULE_CONFIG_TRACE_TICK_START=1
    ZULE_CONFIG_TRACE_TICK_END=1)
zule_add_test(zule_trace_all integration/zule_trace_test.c zule_test_config_trace_all)

# The task statistics module, alone and with the tick timing module, which shares
# the tick start entry point.
zule_add_test_config(zule_test_config_task_stats
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_MODULE_TASK_STATS=1)
zule_add_test(zule_task_stats integration/zule_task_stats_test.c zule_test_config_task_stats)
zule_add_test_config(zule_test_config_task_stats_tick_timing
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_MODULE_TASK_STATS=1
    ZULE_CONFIG_MODULE_TICK_TIMING=1)
zule_add_test(zule_task_stats_tick_timing integration/zule_task_stats_test.c
    zule_test_config_task_stats_tick_timing)

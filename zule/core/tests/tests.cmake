# The core's test configurations and the tests in each, shared by every build
# of them: on the host, from CMakeLists.txt here, and on targets, such as
# qemu/. The includer defines zule_add_test_config(<config> [<definition>...])
# and zule_add_test(<name> <source> <config>); each build has them in its own
# harness.cmake, under zule/tests/unit/.
set(ZULE_TEST_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Default settings: hooks, the timebase, and checks are compiled away.
zule_add_test_config(zule_test_config_default)
zule_add_test(zule_core zule_scheduler_test.c zule_test_config_default)
zule_add_test(zule_schedule zule_schedule_test.c zule_test_config_default)
zule_add_test(zule_runner zule_test.c zule_test_config_default)
zule_add_test(zule_switch zule_switch_test.c zule_test_config_default)

# The timebase and every user hook.
zule_add_test_config(zule_test_config_hooks
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_USER_HOOK_TICK_START=1
    ZULE_CONFIG_USER_HOOK_TICK_END=1
    ZULE_CONFIG_USER_HOOK_TICK_TASK_RELEASE=1
    ZULE_CONFIG_USER_HOOK_TICK_SCHEDULE_SWITCH=1
    ZULE_CONFIG_USER_HOOK_TASK_START=1
    ZULE_CONFIG_USER_HOOK_TASK_END=1)
zule_add_test(zule_hooks zule_hook_test.c zule_test_config_hooks)

# The timebase read, which needs the timebase and nothing else.
zule_add_test_config(zule_test_config_timebase ZULE_CONFIG_TIMEBASE=1)
zule_add_test(zule_timebase zule_timebase_test.c zule_test_config_timebase)

# The watchdog callback, which needs no other feature, not even the timebase.
zule_add_test_config(zule_test_config_watchdog ZULE_CONFIG_WATCHDOG=1)
zule_add_test(zule_watchdog zule_watchdog_test.c zule_test_config_watchdog)

# Schedule switching with the hooks that show its order among tick events.
zule_add_test_config(zule_test_config_switch_hooks
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_USER_HOOK_TICK_START=1
    ZULE_CONFIG_USER_HOOK_TICK_TASK_RELEASE=1
    ZULE_CONFIG_USER_HOOK_TICK_SCHEDULE_SWITCH=1)
zule_add_test(zule_switch_hooks zule_switch_test.c zule_test_config_switch_hooks)

# The slot count, which needs no other feature, not even the timebase.
zule_add_test_config(zule_test_config_slot_count ZULE_CONFIG_SLOT_COUNT=1)
zule_add_test(zule_slot_count zule_slot_count_test.c zule_test_config_slot_count)

# The tick timing check, with a 10 us tolerance and the tick start hook, which
# shares the check's time read.
zule_add_test_config(zule_test_config_tick_check
    ZULE_CONFIG_TIMEBASE=1
    ZULE_CONFIG_TICK_CHECK=1
    ZULE_CONFIG_TICK_TOLERANCE_US=10
    ZULE_CONFIG_USER_HOOK_TICK_START=1)
zule_add_test(zule_tick_check zule_tick_check_test.c zule_test_config_tick_check
    CASES deviation_signed init_limits within_tolerance late_tick early_tick slow_drift lost_tick
          timebase_wrap other_fault_deviation fault_before_release)

# POSIX target: the host, through Zule's POSIX port. The trace goes to standard
# output; see trace_sink.c.
set(ZULE_PORT posix CACHE STRING "Zule port")

function(example_target_configure executable)
    target_sources(${executable} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/trace_sink.c")
endfunction()

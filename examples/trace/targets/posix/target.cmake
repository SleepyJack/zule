# POSIX target: the host, through Zule's POSIX port. The example's tasks spend
# their time in nanosleep(), and it writes its trace to a file, so it declares
# the POSIX version those need.
set(ZULE_PORT posix CACHE STRING "Zule port")

function(example_target_configure target)
    target_compile_definitions(${target} PRIVATE _POSIX_C_SOURCE=200809L)
endfunction()

# nucleo-f411re target: ST's NUCLEO-F411RE board, whose STM32F411RE is a
# Cortex-M4, through Zule's Cortex-M port. The port settings in this directory
# give the clock the board starts in; see the board support for what sets it.
set(ZULE_PORT cortex_m CACHE STRING "Zule port")
set(ZULE_USER_PORT_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}")
include("${CMAKE_CURRENT_LIST_DIR}/../../../common/targets/nucleo-f411re/board.cmake")

function(example_target_configure executable)
    example_nucleo_f411re_board(${executable})
endfunction()

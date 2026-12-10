# qemu-mps2-an385 target: QEMU's emulation of Arm's MPS2 board with a Cortex-M3,
# through Zule's Cortex-M port. The port settings in this directory give the
# board's clock. The board support links rdimon, so what the example prints,
# its exported trace included, reaches the host's console over semihosting.
set(ZULE_PORT cortex_m CACHE STRING "Zule port")
set(ZULE_USER_PORT_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}")
include("${CMAKE_CURRENT_LIST_DIR}/../../../common/targets/qemu-mps2-an385/board.cmake")

function(example_target_configure executable)
    example_qemu_mps2_an385_board(${executable})
endfunction()

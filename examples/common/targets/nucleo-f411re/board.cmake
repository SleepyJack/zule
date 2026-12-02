# Board support for the NUCLEO-F411RE, shared by the examples' nucleo-f411re
# targets; see README.md. Include it from a target's target.cmake.
enable_language(ASM)
set(EXAMPLE_NUCLEO_F411RE_DIR "${CMAKE_CURRENT_LIST_DIR}")

# example_nucleo_f411re_board(<executable>)
#
# Add the start-up code and linker script to <executable>, which links with
# newlib-nano, the Arm GNU toolchain's small C library, and its stub system
# calls: this board has no console, so nothing reaches a host. Also write
# <executable>.bin beside the ELF file, which is what the on-board debugger's
# mass storage device takes.
function(example_nucleo_f411re_board executable)
    target_sources(${executable} PRIVATE
        "${EXAMPLE_NUCLEO_F411RE_DIR}/startup.S" "${EXAMPLE_NUCLEO_F411RE_DIR}/board.c")
    target_link_options(${executable} PRIVATE
        -nostartfiles --specs=nano.specs --specs=nosys.specs
        "-T${EXAMPLE_NUCLEO_F411RE_DIR}/nucleo-f411re.ld")
    set_property(TARGET ${executable} APPEND PROPERTY
        LINK_DEPENDS "${EXAMPLE_NUCLEO_F411RE_DIR}/nucleo-f411re.ld")
    add_custom_command(TARGET ${executable} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:${executable}>"
                "$<TARGET_FILE_DIR:${executable}>/${executable}.bin"
        COMMENT "Writing ${executable}.bin for the board")
endfunction()

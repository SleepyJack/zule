# Build with debug information, included by tools/build.py --debug through
# CMAKE_PROJECT_TOP_LEVEL_INCLUDES.
#
# The flags are appended rather than set, so what a preset and a toolchain give
# a target stays as it is: the optimization level and NDEBUG come from the build
# type and are untouched, and the image a target loads is the same one, since
# debug information goes in sections a loader does not take. What it adds is the
# line tables an optimized build leaves out, which are what tell a debugger the
# source line a halted program is on.
#
# Level 3 rather than the default 2, which adds the macro definitions, so a
# debugger can say what a build's configuration macros expanded to rather than
# the reader working it out from the headers. It costs file size and nothing
# else: for the minimal example the ELF file roughly doubles, and the image is
# unchanged.
#
# Debugging an optimized build is the point: a lower optimization level would be
# a different binary from the one that was measured or flashed. Asking for one
# is a separate, deliberate choice, by configuring with another build type.
#
# Assembly as well as C, so a halt in the port's exception entry or a board's
# startup code names a line too.
string(APPEND CMAKE_C_FLAGS " -g3")
string(APPEND CMAKE_ASM_FLAGS " -g3")

# Build with debug information, included by tools/build.py --debug through
# CMAKE_PROJECT_TOP_LEVEL_INCLUDES.
#
# The flags are appended rather than set, so what a preset and a toolchain give
# a target stays as it is: the optimization level and NDEBUG are untouched, and
# the image a target loads is the same one, since debug information goes in
# sections a loader does not take. What it adds is the line tables an optimized
# build leaves out, which are what tell a debugger the source line a halted
# program is on.
#
# Assembly as well as C, so a halt in the port's exception entry or a board's
# startup code names a line too.
string(APPEND CMAKE_C_FLAGS " -g")
string(APPEND CMAKE_ASM_FLAGS " -g")

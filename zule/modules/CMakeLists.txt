# The modules are built into the Zule library, defined in zule/CMakeLists.txt
# from zule/zule_sources.txt, so that they can use the core API without a link
# cycle. This directory adds their tests.
if(ZULE_BUILD_TESTS)
    add_subdirectory(tests)
endif()

#
# This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
#
# This file is free software; as a special exception the author gives
# unlimited permission to copy and/or distribute it, with or without
# modifications, as long as this notice is preserved.
#
# This program is distributed in the hope that it will be useful, but
# WITHOUT ANY WARRANTY, to the extent permitted by law; without even the
# implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
#
CollectSourceFiles(
        ${CMAKE_CURRENT_SOURCE_DIR}
        PRIVATE_SOURCES
)

if(NOT TARGET scripts)
    list(FILTER PRIVATE_SOURCES EXCLUDE REGEX "/server/scripts/")
endif()

include_directories(
        "${CMAKE_CURRENT_SOURCE_DIR}/mocks"
)

add_executable(
        unit_tests
        ${PRIVATE_SOURCES}
)

target_link_libraries(
        unit_tests
        acore-core-interface
        game
        gtest_main
        gmock_main
        game-interface
)

# Add module test sources if any modules registered tests
get_property(MODULE_TEST_SOURCES GLOBAL PROPERTY ACORE_MODULE_TEST_SOURCES)
get_property(MODULE_TEST_INCLUDES GLOBAL PROPERTY ACORE_MODULE_TEST_INCLUDES)

if(MODULE_TEST_SOURCES)
    target_sources(unit_tests PRIVATE ${MODULE_TEST_SOURCES})
    message(STATUS "Added module tests to unit_tests target")
endif()

if(MODULE_TEST_INCLUDES)
    list(REMOVE_DUPLICATES MODULE_TEST_INCLUDES)
    target_include_directories(unit_tests PRIVATE ${MODULE_TEST_INCLUDES})
    message(STATUS "Added module test includes to unit_tests target")
endif()

# Link modules library to tests so module code is available
if(TARGET modules)
    target_link_libraries(unit_tests modules)
endif()

# Script AI fixtures and Playerbots encounter helpers use the production script implementations.
if(TARGET scripts)
    target_include_directories(unit_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/server/scripts")
    target_link_libraries(unit_tests scripts game)
endif()

add_test(
        NAME
        unit
        COMMAND
        $<TARGET_FILE:unit_tests>
)

if(WIN32 AND EXISTS "${MYSQL_LIBRARY}")
    # Let Windows find the MySQL runtime beside the selected import library.
    get_filename_component(MYSQL_RUNTIME_DIRECTORY "${MYSQL_LIBRARY}" DIRECTORY)
    string(REPLACE ";" "\\;" UNIT_TEST_RUNTIME_PATH "${MYSQL_RUNTIME_DIRECTORY};$ENV{PATH}")
    set_tests_properties(unit PROPERTIES ENVIRONMENT "PATH=${UNIT_TEST_RUNTIME_PATH}")
endif()

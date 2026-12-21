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

set(STATIC_SCRIPT_SOURCES)
if(TARGET scripts)
    get_target_property(STATIC_SCRIPT_SOURCES scripts SOURCES)
endif()

# The script-loader target also exists for disabled/minimal profiles without the ICC implementation.
if(NOT "${CMAKE_SOURCE_DIR}/src/server/scripts/Northrend/IcecrownCitadel/boss_blood_prince_council.cpp"
        IN_LIST STATIC_SCRIPT_SOURCES)
    list(FILTER PRIVATE_SOURCES EXCLUDE REGEX "/server/scripts/IcecrownCitadel/")
endif()

if(NOT "${CMAKE_SOURCE_DIR}/src/server/scripts/Outland/HellfireCitadel/HellfireRamparts/boss_omor_the_unscarred.cpp"
        IN_LIST STATIC_SCRIPT_SOURCES)
    list(FILTER PRIVATE_SOURCES EXCLUDE REGEX "/server/scripts/HellfireRamparts/")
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
        mysql
)

# Exercise transaction error paths without linking the gameplay and module implementations.
add_executable(transaction_outcome_tests EXCLUDE_FROM_ALL
    server/game/Accounts/DatabaseTransactionOutcomeTest.cpp
    server/game/Accounts/DatabaseTransactionNativeTest.cpp
    server/game/Accounts/CharacterChangeRegistryTest.cpp
    server/game/Maps/SpawnEntryCandidatesTest.cpp)
target_include_directories(transaction_outcome_tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/server/game/Accounts"
    "${CMAKE_SOURCE_DIR}/src/server/game/Entities/Object"
    "${CMAKE_SOURCE_DIR}/src/server/game/Maps"
    "${CMAKE_SOURCE_DIR}/src/server/shared/Packets")
target_link_libraries(transaction_outcome_tests PRIVATE acore-core-interface database mysql gtest_main)

# Focused native ownership/transaction/spawn checks for instrumented core-only builds.
# It is opt-in; the release unit_tests target and mandatory inventory remain complete.
add_executable(character_change_tests EXCLUDE_FROM_ALL
    mocks/TestCreature.cpp
    mocks/TestMap.cpp
    server/game/Accounts/CharacterChangeMgrTest.cpp
    server/game/Accounts/CharacterChangeRegistryTest.cpp
    server/game/Accounts/CharacterRecountNativeTest.cpp
    server/game/Accounts/DatabaseTransactionNativeTest.cpp
    server/game/Accounts/DatabaseTransactionOutcomeTest.cpp
    server/game/Mails/MailListRefillTest.cpp
    server/game/Maps/NativeSpawnGroupTest.cpp
    server/game/Maps/SpawnCatalogQueryTest.cpp
    server/game/Maps/SpawnEntryCandidatesTest.cpp
    server/game/Server/CharCreateRulesTest.cpp
    server/game/Server/ByteBufferAlignmentTest.cpp
    server/game/Server/NetworkPrivacyTest.cpp
    server/game/Spells/ItemCooldownDurationsTest.cpp)
target_link_libraries(character_change_tests PRIVATE
    acore-core-interface game gtest_main gmock_main game-interface mysql)
if(TARGET modules)
    target_link_libraries(character_change_tests PRIVATE modules)
endif()
if(TARGET scripts)
    target_link_libraries(character_change_tests PRIVATE scripts game)
endif()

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

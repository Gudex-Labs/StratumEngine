add_executable(StratumFoundationTests foundation_tests.cpp)
stratum_target(StratumFoundationTests)
target_link_libraries(StratumFoundationTests PRIVATE Stratum::Core)
target_include_directories(StratumFoundationTests PRIVATE "${PROJECT_SOURCE_DIR}/core/src")
set(fixture_dir "${CMAKE_BINARY_DIR}/fixtures/$<CONFIG>")
foreach(fixture IN ITEMS InitFailure StartFailure BadAbi NoEntry)
    add_library(Fixture${fixture} MODULE rollback_fixture.cpp)
    stratum_target(Fixture${fixture})
    target_compile_definitions(Fixture${fixture} PRIVATE FIXTURE_${fixture})
    target_link_libraries(Fixture${fixture} PRIVATE Stratum::ABI)
    set_target_properties(Fixture${fixture} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${fixture_dir}" LIBRARY_OUTPUT_DIRECTORY "${fixture_dir}")
endforeach()
add_dependencies(StratumFoundationTests StratumDiagnostics StratumSampleCounter
    FixtureInitFailure FixtureStartFailure FixtureBadAbi FixtureNoEntry)

foreach(scenario IN ITEMS clock config logging registry events tasks graph paths rollback_init rollback_start
        abi_entry lifecycle reparse)
    add_test(NAME foundation.${scenario} COMMAND StratumFoundationTests "${scenario}"
        "$<TARGET_FILE_DIR:StratumRuntime>/modules" "${fixture_dir}")
    set_tests_properties(foundation.${scenario} PROPERTIES TIMEOUT 25)
endforeach()

foreach(check IN ITEMS runtime cli inspector artifacts boundaries)
    add_test(NAME integration.${check} COMMAND "${CMAKE_COMMAND}"
        "-DCASE=${check}" "-DCFG=$<CONFIG>" "-DBIN=$<TARGET_FILE_DIR:StratumRuntime>"
        "-DBUILD_EDITOR=${STRATUM_BUILD_EDITOR}" "-DSOURCE=${PROJECT_SOURCE_DIR}"
        "-DBUILD=${CMAKE_BINARY_DIR}" "-DDUMPBIN=${CMAKE_LINKER}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/integration.cmake")
    set_tests_properties(integration.${check} PROPERTIES TIMEOUT 30)
endforeach()

add_test(NAME integration.discovery COMMAND "${CMAKE_COMMAND}"
    "-DCFG=$<CONFIG>" "-DTEST_ROOT=${CMAKE_BINARY_DIR}/test-discovery"
    "-DCACHE=${STRATUM_DEP_CACHE}" "-DSOURCE=${PROJECT_SOURCE_DIR}"
    "-DINSTANCE=${CMAKE_GENERATOR_INSTANCE}" -P "${CMAKE_CURRENT_SOURCE_DIR}/discovery.cmake")
set_tests_properties(integration.discovery PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)



add_subdirectory(math)
add_subdirectory(render)

if(STRATUM_BUILD_EDITOR)
    add_subdirectory(editor)
endif()
add_subdirectory(world)
add_subdirectory(brush)

add_subdirectory(materials)

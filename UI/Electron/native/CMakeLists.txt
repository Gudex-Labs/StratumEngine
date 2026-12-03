add_executable(StratumEditorBridge main.cpp)
stratum_target(StratumEditorBridge)
target_link_libraries(StratumEditorBridge PRIVATE Stratum::Core StratumJson StratumWindowContract StratumDemoContract StratumWorldContract StratumAssetsContract)
stratum_stage_modules(StratumEditorBridge editor)
option(STRATUM_RENDER_GPU_TESTS "Register real desktop OpenGL acceptance tests" OFF)
if(BUILD_TESTING AND STRATUM_RENDER_GPU_TESTS)
    add_test(NAME electron.bridge_native COMMAND "${CMAKE_COMMAND}"
        "-DBRIDGE=$<TARGET_FILE:StratumEditorBridge>" "-DOUT=${CMAKE_BINARY_DIR}/electron-tests/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke.cmake")
    set_tests_properties(electron.bridge_native PROPERTIES LABELS gpu RUN_SERIAL TRUE TIMEOUT 40)
endif()

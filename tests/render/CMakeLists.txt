add_executable(StratumRendererTests render_tests.cpp)
stratum_target(StratumRendererTests)
target_link_libraries(StratumRendererTests PRIVATE Stratum::Math StratumRendererContract)
target_include_directories(StratumRendererTests PRIVATE
    "${PROJECT_SOURCE_DIR}/modules/Renderer/src" "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")

foreach(case IN ITEMS descriptors geometry)
    add_test(NAME renderer.${case} COMMAND StratumRendererTests "${case}")
endforeach()

add_test(NAME renderer.profile COMMAND "${CMAKE_COMMAND}"
    "-DBIN=$<TARGET_FILE_DIR:StratumRuntime>" "-DEDITOR=${STRATUM_BUILD_EDITOR}"
    "-DDUMPBIN=${CMAKE_LINKER}" -P "${CMAKE_CURRENT_SOURCE_DIR}/profile.cmake")
set_tests_properties(renderer.profile PROPERTIES TIMEOUT 20)

option(STRATUM_RENDER_GPU_TESTS "Register real desktop OpenGL acceptance tests" OFF)
if(STRATUM_BUILD_EDITOR AND STRATUM_RENDER_GPU_TESTS)
    set(out "${CMAKE_BINARY_DIR}/renderer-tests/$<CONFIG>")
    add_test(NAME renderer.gpu_smoke COMMAND StratumRenderLab --gpu-test --out "${out}/gpu")
    add_test(NAME renderer.gpu_cycles COMMAND StratumRenderLab --cycles 20 --out "${out}/cycles")
    add_test(NAME renderer.gpu_rollback COMMAND "${CMAKE_COMMAND}"
        "-DLAB=$<TARGET_FILE:StratumRenderLab>" "-DOUT=${out}/rollback"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/rollback.cmake")
    set_tests_properties(renderer.gpu_smoke renderer.gpu_cycles renderer.gpu_rollback
        PROPERTIES LABELS gpu RUN_SERIAL TRUE TIMEOUT 120)
endif()

add_executable(StratumGridPolicyTests grid_policy_tests.cpp)
stratum_target(StratumGridPolicyTests)
target_link_libraries(StratumGridPolicyTests PRIVATE StratumRendererContract)
add_test(NAME renderer.grid_policy COMMAND StratumGridPolicyTests)

if(STRATUM_BUILD_EDITOR)
    add_executable(StratumRenderLab main.cpp gpu_checks.cpp)
    stratum_target(StratumRenderLab)
    target_link_libraries(StratumRenderLab PRIVATE Stratum::Core Stratum::Math StratumWindowContract
        StratumDemoContract)
    target_include_directories(StratumRenderLab PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    stratum_stage_modules(StratumRenderLab editor)
    add_custom_command(TARGET StratumRenderLab POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/invalid.vert"
          "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/renderer/qa-invalid.vert" VERBATIM)
endif()

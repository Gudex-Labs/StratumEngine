if(STRATUM_BUILD_EDITOR)
    set(registry "${PROJECT_SOURCE_DIR}/third_party/khronos/include")
    file(SHA256 "${registry}/GL/glcorearb.h" gl_hash)
    file(SHA256 "${registry}/KHR/khrplatform.h" platform_hash)
    if(NOT gl_hash STREQUAL "65fae555a8b3b5709099837001e0c14228b3e45651e2d0fa2ad22649833921e1" OR
       NOT platform_hash STREQUAL "7b1e01aaa7ad8f6fc34b5c7bdf79ebf5189bb09e2c4d2e79fc5d350623d11e83")
        message(FATAL_ERROR "Vendored Khronos header SHA-256 differs from the Stage 03 pin")
    endif()
    add_library(StratumRenderer MODULE src/module.cpp src/device.cpp src/resources.cpp src/frame.cpp)
    stratum_module(StratumRenderer manifest.json)
    target_link_libraries(StratumRenderer PRIVATE Stratum::Math StratumRendererContract StratumWindowContract StratumMaterialContract)
    target_include_directories(StratumRenderer SYSTEM PRIVATE "${registry}")
    add_custom_target(StratumRendererAssets
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/renderer"
        VERBATIM)
    add_dependencies(StratumRenderer StratumRendererAssets)
endif()

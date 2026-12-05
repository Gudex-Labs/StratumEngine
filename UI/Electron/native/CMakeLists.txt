function(stratum_editor_bridge target)
    add_executable(${target} main.cpp)
    stratum_target(${target})
    target_link_libraries(${target} PRIVATE Stratum::Core StratumJson StratumWindowContract StratumDemoContract StratumWorldContract StratumAssetsContract opengl32 ole32 uuid)
    target_include_directories(${target} SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/third_party/khronos/include")
endfunction()

stratum_editor_bridge(StratumEditorBridge)
stratum_stage_modules(StratumEditorBridge editor)
option(STRATUM_RENDER_GPU_TESTS "Register real desktop OpenGL acceptance tests" OFF)
if(BUILD_TESTING)
    add_executable(StratumViewportPolicyTests viewport_policy_tests.cpp)
    stratum_target(StratumViewportPolicyTests)
    add_test(NAME electron.viewport_policy COMMAND StratumViewportPolicyTests)
    add_executable(StratumViewportIdleTests viewport_idle_tests.cpp)
    stratum_target(StratumViewportIdleTests)
    target_link_libraries(StratumViewportIdleTests PRIVATE StratumJson)
    add_test(NAME electron.viewport_idle COMMAND StratumViewportIdleTests)
    stratum_editor_bridge(StratumEditorGpuTest)
    target_compile_definitions(StratumEditorGpuTest PRIVATE STRATUM_GPU_TEST_TOOL)
    add_dependencies(StratumEditorGpuTest StratumEditorBridge)
endif()
if(BUILD_TESTING AND STRATUM_RENDER_GPU_TESTS)
    add_test(NAME electron.bridge_native COMMAND "${CMAKE_COMMAND}"
        "-DBRIDGE=$<TARGET_FILE:StratumEditorGpuTest>" "-DOUT=${CMAKE_BINARY_DIR}/electron-tests/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke.cmake")
    set_tests_properties(electron.bridge_native PROPERTIES LABELS gpu RUN_SERIAL TRUE TIMEOUT 40)
endif()

# Optional Vulkan editor bridge, separate binary; the default OpenGL bridge and
# diagnostic executable do not link Vulkan or depend on the SDK.
if(STRATUM_VULKAN_PREVIEW)
    find_package(Vulkan 1.1 REQUIRED COMPONENTS glslc shaderc_combined)
    # Reuse the SDK's SPIRV-Reflect sources rather than implementing binary reflection.
    # The Windows SDK provides source and headers; no network download or runtime DLL.
    find_path(STRATUM_SPIRV_REFLECT_INCLUDE spirv_reflect.h
        HINTS ${Vulkan_INCLUDE_DIRS} "$ENV{VULKAN_SDK}/Include" "$ENV{VULKAN_SDK}/Source"
        PATH_SUFFIXES SPIRV-Reflect spirv-reflect spirv_reflect)
    find_file(STRATUM_SPIRV_REFLECT_SOURCE spirv_reflect.c
        HINTS "${STRATUM_SPIRV_REFLECT_INCLUDE}" "$ENV{VULKAN_SDK}/Source" "$ENV{VULKAN_SDK}/Include"
        PATH_SUFFIXES SPIRV-Reflect spirv-reflect spirv_reflect)
    if(NOT STRATUM_SPIRV_REFLECT_INCLUDE OR NOT STRATUM_SPIRV_REFLECT_SOURCE)
        message(FATAL_ERROR "MX.03b requires SPIRV-Reflect source/header from Vulkan SDK (Source/Include, SPIRV-Reflect). Install the SDK development components.")
    endif()
    add_library(StratumSpirvReflect STATIC "${STRATUM_SPIRV_REFLECT_SOURCE}")
    target_include_directories(StratumSpirvReflect SYSTEM PUBLIC "${STRATUM_SPIRV_REFLECT_INCLUDE}" ${Vulkan_INCLUDE_DIRS})
    target_compile_definitions(StratumSpirvReflect PUBLIC SPIRV_REFLECT_USE_SYSTEM_SPIRV_H)
    stratum_editor_bridge(StratumEditorBridgeVulkan)
    target_sources(StratumEditorBridgeVulkan PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
    target_link_libraries(StratumEditorBridgeVulkan PRIVATE Vulkan::Vulkan Vulkan::shaderc_combined StratumSpirvReflect StratumWorldModel Stratum::Math user32 gdi32)
    target_include_directories(StratumEditorBridgeVulkan PRIVATE "${PROJECT_SOURCE_DIR}/tools/VulkanPreview" "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    target_compile_definitions(StratumEditorBridgeVulkan PRIVATE STRATUM_VULKAN_EDITOR VK_USE_PLATFORM_WIN32_KHR)
    add_dependencies(StratumEditorBridgeVulkan StratumEditorBridge StratumVulkanPreviewShaders)
    if(BUILD_TESTING)
        add_executable(StratumMaterialXVkBindingsTests "${PROJECT_SOURCE_DIR}/tools/VulkanPreview/materialx_capture_tests.cpp" "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
        stratum_target(StratumMaterialXVkBindingsTests)
        target_compile_definitions(StratumMaterialXVkBindingsTests PRIVATE STRATUM_MX_REFLECTION_TEST)
        target_include_directories(StratumMaterialXVkBindingsTests PRIVATE "${PROJECT_SOURCE_DIR}/tools/VulkanPreview" "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
        target_link_libraries(StratumMaterialXVkBindingsTests PRIVATE Vulkan::shaderc_combined StratumSpirvReflect StratumMaterialXAsset StratumWorldModel StratumDemoContract)
        add_test(NAME materials.materialx_vk_bindings COMMAND StratumMaterialXVkBindingsTests "$<TARGET_FILE_DIR:StratumMaterialXVkBindingsTests>/materialx")
    endif()
endif()

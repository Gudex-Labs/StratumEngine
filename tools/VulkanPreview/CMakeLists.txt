option(STRATUM_VULKAN_PREVIEW "Build native experimental Vulkan preview (requires Vulkan SDK)" OFF)
if(STRATUM_BUILD_EDITOR AND STRATUM_VULKAN_PREVIEW)
    find_package(Vulkan 1.1 REQUIRED COMPONENTS glslc)
    add_executable(StratumVulkanPreview main.cpp "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
    stratum_target(StratumVulkanPreview)
    target_link_libraries(StratumVulkanPreview PRIVATE Vulkan::Vulkan Stratum::Math StratumWorldModel StratumDemoContract user32 gdi32)
    target_include_directories(StratumVulkanPreview PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src" "${PROJECT_SOURCE_DIR}/UI/Electron/native")
    target_compile_definitions(StratumVulkanPreview PRIVATE VK_USE_PLATFORM_WIN32_KHR)
    # ZIP patches can preserve older source timestamps. Always compile these ten
    # small shaders, and use versioned names so Preview.1 artifacts cannot be
    # loaded by the provider pipeline. Keep Debug/Release outputs independent.
    set(shader_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets/vulkan-preview")
    add_custom_target(StratumVulkanPreviewShaders
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_dir}"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/preview.vert" -o "${shader_dir}/parity-v3c2.vert.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/preview.frag" -o "${shader_dir}/parity-v3c2.frag.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/post.vert" -o "${shader_dir}/parity-v3c2-post.vert.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/post.frag" -o "${shader_dir}/parity-v3c2-post.frag.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/shadow.vert" -o "${shader_dir}/parity-v3c2-shadow.vert.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/shadow.frag" -o "${shader_dir}/parity-v3c2-shadow.frag.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/sky.frag" -o "${shader_dir}/parity-v3c2-sky.frag.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/grid.frag" -o "${shader_dir}/parity-grid09.frag.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O "${CMAKE_CURRENT_SOURCE_DIR}/shaders/overlay.vert" -o "${shader_dir}/parity-v3c2-overlay.vert.spv"
        COMMAND Vulkan::glslc --target-env=vulkan1.1 -O "${CMAKE_CURRENT_SOURCE_DIR}/shaders/overlay.frag" -o "${shader_dir}/parity-v3c2-overlay.frag.spv"
        BYPRODUCTS "${shader_dir}/parity-v3c2-overlay.vert.spv" "${shader_dir}/parity-v3c2-overlay.frag.spv" "${shader_dir}/parity-v3c2.vert.spv" "${shader_dir}/parity-v3c2.frag.spv" "${shader_dir}/parity-v3c2-post.vert.spv" "${shader_dir}/parity-v3c2-post.frag.spv" "${shader_dir}/parity-v3c2-shadow.vert.spv" "${shader_dir}/parity-v3c2-shadow.frag.spv" "${shader_dir}/parity-v3c2-sky.frag.spv" "${shader_dir}/parity-grid09.frag.spv"
        COMMENT "Compiling Vulkan HDR, CSM, sky, grid and post-process SPIR-V (always, independent of timestamps)"
        VERBATIM)
    add_dependencies(StratumVulkanPreview StratumVulkanPreviewShaders)
    if(BUILD_TESTING)
        add_test(NAME vulkan.preview_hwnd COMMAND StratumVulkanPreview --test --validation)
        add_test(NAME vulkan.gallery_hwnd COMMAND StratumVulkanPreview --test --validation --gallery "${PROJECT_SOURCE_DIR}/tests/fixtures/SourceLightingGallery")
        add_test(NAME vulkan.editor_hwnd COMMAND StratumVulkanPreview --test --validation --editor --gallery "${PROJECT_SOURCE_DIR}/tests/fixtures/SourceLightingGallery")
        set_tests_properties(vulkan.preview_hwnd vulkan.gallery_hwnd vulkan.editor_hwnd PROPERTIES LABELS "gpu;vulkan" RUN_SERIAL TRUE TIMEOUT 90)
    endif()
endif()
# These tests require no Vulkan loader, SDK or GPU.
if(BUILD_TESTING)
    add_executable(StratumVulkanPolicyTests policy_tests.cpp)
    stratum_target(StratumVulkanPolicyTests)
    target_link_libraries(StratumVulkanPolicyTests PRIVATE Stratum::Math)
    target_include_directories(StratumVulkanPolicyTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    add_test(NAME vulkan.preview_policy COMMAND StratumVulkanPolicyTests)
    add_executable(StratumVulkanImagePolicyTests image_policy_tests.cpp)
    stratum_target(StratumVulkanImagePolicyTests)
    add_test(NAME vulkan.image_policy COMMAND StratumVulkanImagePolicyTests)
    add_executable(StratumVulkanLightingPolicyTests lighting_policy_tests.cpp)
    stratum_target(StratumVulkanLightingPolicyTests)
    target_link_libraries(StratumVulkanLightingPolicyTests PRIVATE Stratum::Math)
    target_include_directories(StratumVulkanLightingPolicyTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    add_test(NAME vulkan.lighting_policy COMMAND StratumVulkanLightingPolicyTests)
    add_executable(StratumVulkanEditorPolicyTests editor_policy_tests.cpp)
    stratum_target(StratumVulkanEditorPolicyTests)
    target_link_libraries(StratumVulkanEditorPolicyTests PRIVATE Stratum::Math)
    target_include_directories(StratumVulkanEditorPolicyTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src" "${PROJECT_SOURCE_DIR}/UI/Electron/native")
    add_test(NAME vulkan.editor_policy COMMAND StratumVulkanEditorPolicyTests)
endif()

# The real World/RenderDemo submission path is tested even without the Vulkan SDK.
if(BUILD_TESTING AND STRATUM_BUILD_EDITOR)
    add_executable(StratumVulkanProviderSceneTests provider_tests.cpp "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
    stratum_target(StratumVulkanProviderSceneTests)
    target_link_libraries(StratumVulkanProviderSceneTests PRIVATE StratumWorldModel StratumDemoContract)
    target_include_directories(StratumVulkanProviderSceneTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    add_test(NAME vulkan.provider_scene COMMAND StratumVulkanProviderSceneTests "${PROJECT_SOURCE_DIR}/tests/fixtures/SourceLightingGallery")
    add_executable(StratumVulkanEditorIntegrationTests editor_integration_tests.cpp "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
    stratum_target(StratumVulkanEditorIntegrationTests)
    target_link_libraries(StratumVulkanEditorIntegrationTests PRIVATE StratumWorldModel StratumDemoContract)
    target_include_directories(StratumVulkanEditorIntegrationTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src" "${PROJECT_SOURCE_DIR}/UI/Electron/native")
    add_test(NAME vulkan.editor_integration COMMAND StratumVulkanEditorIntegrationTests "${PROJECT_SOURCE_DIR}/tests/fixtures/SourceLightingGallery")
    add_executable(StratumVulkanSharedWorldTests shared_world_tests.cpp "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
    stratum_target(StratumVulkanSharedWorldTests)
    target_link_libraries(StratumVulkanSharedWorldTests PRIVATE StratumWorldModel StratumDemoContract)
    target_include_directories(StratumVulkanSharedWorldTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    add_test(NAME vulkan.shared_world COMMAND StratumVulkanSharedWorldTests "${PROJECT_SOURCE_DIR}/tests/fixtures/SourceLightingGallery")
endif()

if(BUILD_TESTING AND STRATUM_BUILD_EDITOR)
    add_executable(StratumMaterialXCaptureTests materialx_capture_tests.cpp "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src/demo.cpp")
    stratum_target(StratumMaterialXCaptureTests)
    target_link_libraries(StratumMaterialXCaptureTests PRIVATE StratumWorldModel StratumDemoContract StratumMaterialXAsset)
    target_include_directories(StratumMaterialXCaptureTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/RenderDemo/src")
    add_test(NAME vulkan.materialx_capture COMMAND StratumMaterialXCaptureTests "$<TARGET_FILE_DIR:StratumMaterialXCaptureTests>/materialx")
endif()

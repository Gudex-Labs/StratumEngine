add_executable(StratumMaterialTests material_tests.cpp)
stratum_target(StratumMaterialTests)
target_link_libraries(StratumMaterialTests PRIVATE Stratum::Materials)
add_test(NAME materials.descriptor COMMAND StratumMaterialTests)

# CPU-only texture byte contract, also in the headless profile.
add_executable(StratumTexturePixelTests texture_pixels_tests.cpp)
stratum_target(StratumTexturePixelTests)
target_include_directories(StratumTexturePixelTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/Assets/src")
target_link_libraries(StratumTexturePixelTests PRIVATE StratumAssetsContract)
add_test(NAME assets.texture_pixels COMMAND StratumTexturePixelTests)

# Source generation and typed IR run even without an editor or graphics SDK.
add_executable(StratumShaderGraphTests shader_graph_tests.cpp)
stratum_target(StratumShaderGraphTests)
target_link_libraries(StratumShaderGraphTests PRIVATE Stratum::Materials)
add_test(NAME materials.shader_graph COMMAND StratumShaderGraphTests)

# The existing Vulkan SDK is the only additional compiler dependency. Both
# generated dialects must actually compile to SPIR-V; no GPU is required.
if(STRATUM_BUILD_EDITOR AND STRATUM_VULKAN_PREVIEW)
    find_package(Vulkan 1.1 REQUIRED COMPONENTS glslc)
    add_test(NAME materials.shader_graph_sdk COMMAND "${CMAKE_COMMAND}"
        "-DGENERATOR=$<TARGET_FILE:StratumShaderGraphTests>" "-DGLSLC=$<TARGET_FILE:Vulkan::glslc>"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/shader-qa/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/shader_graph_sdk.cmake")
    set_tests_properties(materials.shader_graph_sdk PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
endif()

add_executable(StratumSceneShaderTests scene_shader_tests.cpp)
stratum_target(StratumSceneShaderTests)
target_link_libraries(StratumSceneShaderTests PRIVATE StratumMaterialContract StratumRendererContract)
target_include_directories(StratumSceneShaderTests PRIVATE "${PROJECT_SOURCE_DIR}/modules/Renderer/src")
add_test(NAME materials.scene_shader COMMAND StratumSceneShaderTests "${PROJECT_SOURCE_DIR}/modules/Renderer/shaders/scene.frag")

# Native Vulkan scene source generation is independent of the Vulkan loader.
add_executable(StratumVulkanGraphSourceTests vulkan_graph_source_tests.cpp)
stratum_target(StratumVulkanGraphSourceTests)
target_link_libraries(StratumVulkanGraphSourceTests PRIVATE StratumMaterialContract)
target_include_directories(StratumVulkanGraphSourceTests PRIVATE "${PROJECT_SOURCE_DIR}/tools/VulkanPreview")
set(vk_graph_scene "${PROJECT_SOURCE_DIR}/tools/VulkanPreview/shaders/preview.frag")
set(vk_graph_light "${PROJECT_SOURCE_DIR}/tools/VulkanPreview/shaders/lighting.glsl")
add_test(NAME materials.vulkan_graph_source COMMAND StratumVulkanGraphSourceTests "${vk_graph_scene}" "${vk_graph_light}")
if(STRATUM_BUILD_EDITOR AND STRATUM_VULKAN_PREVIEW)
    find_package(Vulkan 1.1 REQUIRED COMPONENTS shaderc_combined)
    add_executable(StratumVulkanGraphSpirvTests vulkan_graph_source_tests.cpp)
    stratum_target(StratumVulkanGraphSpirvTests)
    target_link_libraries(StratumVulkanGraphSpirvTests PRIVATE StratumMaterialContract Vulkan::shaderc_combined Vulkan::Vulkan)
    target_include_directories(StratumVulkanGraphSpirvTests PRIVATE "${PROJECT_SOURCE_DIR}/tools/VulkanPreview")
    target_compile_definitions(StratumVulkanGraphSpirvTests PRIVATE STRATUM_TEST_SHADERC)
    add_test(NAME materials.vulkan_graph_spirv COMMAND StratumVulkanGraphSpirvTests "${vk_graph_scene}" "${vk_graph_light}")
endif()

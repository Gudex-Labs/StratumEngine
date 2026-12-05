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

# Validate the pinned upstream MaterialX independently of the retired compiler.
add_executable(StratumMaterialXFoundationTests materialx_foundation_tests.cpp)
stratum_target(StratumMaterialXFoundationTests)
target_link_libraries(StratumMaterialXFoundationTests PRIVATE MaterialXFormat MaterialXGenGlsl)
add_test(NAME materials.materialx_foundation COMMAND StratumMaterialXFoundationTests "$<TARGET_FILE_DIR:StratumMaterialXFoundationTests>/materialx")

add_executable(StratumMaterialXAssetTests materialx_asset_tests.cpp)
stratum_target(StratumMaterialXAssetTests)
target_link_libraries(StratumMaterialXAssetTests PRIVATE StratumMaterialXAsset)
add_test(NAME materials.materialx_asset COMMAND StratumMaterialXAssetTests "$<TARGET_FILE_DIR:StratumMaterialXAssetTests>/materialx")
if(STRATUM_BUILD_EDITOR AND STRATUM_VULKAN_PREVIEW)
    find_package(Vulkan 1.1 REQUIRED COMPONENTS glslc)
    add_test(NAME materials.materialx_asset_sdk COMMAND "${CMAKE_COMMAND}"
        "-DGENERATOR=$<TARGET_FILE:StratumMaterialXAssetTests>"
        "-DLIBRARY=$<TARGET_FILE_DIR:StratumMaterialXAssetTests>/materialx"
        "-DGLSLC=$<TARGET_FILE:Vulkan::glslc>"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/materialx-qa/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/materialx_asset_sdk.cmake")
    set_tests_properties(materials.materialx_asset_sdk PROPERTIES TIMEOUT 150)
endif()

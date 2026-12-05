add_library(Stratum::Materials ALIAS StratumMaterialContract)

# Upstream MaterialX document/ShaderGen adapter (also tested headless).
add_library(StratumMaterialXAsset STATIC src/materialx_asset.cpp)
stratum_target(StratumMaterialXAsset)
target_link_libraries(StratumMaterialXAsset PUBLIC StratumMaterialContract PRIVATE MaterialXFormat MaterialXGenGlsl)

add_library(StratumAssetsContract INTERFACE)
target_include_directories(StratumAssetsContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(StratumAssetsContract INTERFACE Stratum::ABI)

add_library(StratumRendererContract INTERFACE)
target_include_directories(StratumRendererContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(StratumRendererContract INTERFACE Stratum::ABI)

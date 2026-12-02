add_library(StratumProbeContract INTERFACE)
target_include_directories(StratumProbeContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(StratumProbeContract INTERFACE Stratum::ABI)

add_library(StratumBrushContract INTERFACE)
target_include_directories(StratumBrushContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(StratumBrushContract INTERFACE Stratum::Math)

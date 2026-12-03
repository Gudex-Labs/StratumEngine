add_library(StratumWorldContract INTERFACE)
target_include_directories(StratumWorldContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(StratumWorldContract INTERFACE Stratum::ABI)

add_library(StratumWindowContract INTERFACE)
target_include_directories(StratumWindowContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(StratumWindowContract INTERFACE Stratum::ABI)

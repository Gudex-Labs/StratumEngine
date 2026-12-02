add_library(StratumCounterContract INTERFACE)
target_include_directories(StratumCounterContract INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(StratumCounterContract INTERFACE Stratum::ABI)

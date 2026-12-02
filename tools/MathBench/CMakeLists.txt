add_executable(StratumMathBench main.cpp)
stratum_target(StratumMathBench)
target_compile_options(StratumMathBench PRIVATE /fp:precise)
target_link_libraries(StratumMathBench PRIVATE Stratum::Math)

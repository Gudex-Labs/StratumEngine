add_executable(StratumRuntime main.cpp)
stratum_target(StratumRuntime)
target_link_libraries(StratumRuntime PRIVATE Stratum::Core)
stratum_stage_modules(StratumRuntime headless runtime)

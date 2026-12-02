add_executable(StratumEditor main.cpp windows.manifest)
stratum_target(StratumEditor)
target_link_libraries(StratumEditor PRIVATE StratumFoundationUI)
stratum_stage_modules(StratumEditor editor headless runtime)


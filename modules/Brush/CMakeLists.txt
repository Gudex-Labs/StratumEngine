add_library(StratumBrush STATIC src/primitives.cpp src/csg.cpp)
add_library(Stratum::Brush ALIAS StratumBrush)
stratum_target(StratumBrush)
target_link_libraries(StratumBrush PUBLIC StratumBrushContract)

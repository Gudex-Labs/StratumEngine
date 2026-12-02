add_library(StratumABI INTERFACE)
add_library(Stratum::ABI ALIAS StratumABI)
target_include_directories(StratumABI INTERFACE include)

add_library(StratumCore STATIC
    src/application.cpp src/config.cpp src/manifest.cpp src/module_manager.cpp
    src/services.cpp src/clock.cpp src/log.cpp platform/windows.cpp platform/library.cpp)
add_library(Stratum::Core ALIAS StratumCore)
stratum_target(StratumCore)
target_link_libraries(StratumCore PUBLIC Stratum::ABI PRIVATE StratumJson shell32 ole32)


add_library(StratumMath STATIC
    src/matrix.cpp
    src/quaternion.cpp
    src/transform.cpp
    src/geometry.cpp
    src/projection.cpp
    src/batch.cpp
    src/batch_scalar.cpp)
add_library(Stratum::Math ALIAS StratumMath)
stratum_target(StratumMath)
target_compile_features(StratumMath PUBLIC cxx_std_20)
target_compile_options(StratumMath PRIVATE /fp:precise)
target_include_directories(StratumMath PUBLIC include)
option(STRATUM_MATH_FORCE_SCALAR "Build the scalar fallback for Math batches" OFF)
if(STRATUM_MATH_FORCE_SCALAR)
    target_compile_definitions(StratumMath PRIVATE STRATUM_MATH_FORCE_SCALAR=1)
endif()

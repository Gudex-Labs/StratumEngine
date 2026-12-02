add_executable(StratumMathTests main.cpp scalar_vector.cpp matrix_trs.cpp rotation.cpp
    geometry.cpp projection_basis.cpp random_batch.cpp)
stratum_target(StratumMathTests)
target_compile_options(StratumMathTests PRIVATE /fp:precise)
target_link_libraries(StratumMathTests PRIVATE Stratum::Math)

set(headers scalar vector matrix quaternion transform geometry projection basis random batch math)
foreach(header IN LISTS headers)
    set(path "${CMAKE_CURRENT_BINARY_DIR}/header_${header}.cpp")
    file(GENERATE OUTPUT "${path}" CONTENT "#include <stratum/math/${header}.hpp>\n")
    list(APPEND include_checks "${path}")
endforeach()
add_library(StratumMathHeaderChecks OBJECT ${include_checks} windows_consumer.cpp)
stratum_target(StratumMathHeaderChecks)
target_compile_options(StratumMathHeaderChecks PRIVATE /fp:precise)
target_link_libraries(StratumMathHeaderChecks PRIVATE Stratum::Math)
add_dependencies(StratumMathTests StratumMathHeaderChecks)

foreach(group IN ITEMS scalar vector matrix inverse quaternion euler interpolation trs
        ray_faces ray_bounds bounds geometry projection camera frustum basis random batch)
    add_test(NAME math.${group} COMMAND StratumMathTests "${group}")
    set_tests_properties(math.${group} PROPERTIES TIMEOUT 15)
endforeach()

add_test(NAME math.bench_cli COMMAND "${CMAKE_COMMAND}" "-DBENCH=$<TARGET_FILE:StratumMathBench>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/bench_cli.cmake")
add_test(NAME math.integration COMMAND "${CMAKE_COMMAND}"
    "-DBIN=$<TARGET_FILE_DIR:StratumRuntime>" "-DBUILD=${CMAKE_BINARY_DIR}"
    "-DSOURCE=${PROJECT_SOURCE_DIR}" "-DBUILD_EDITOR=${STRATUM_BUILD_EDITOR}"
    "-DLINKER=${CMAKE_LINKER}" -P "${CMAKE_CURRENT_SOURCE_DIR}/integration.cmake")
set_tests_properties(math.bench_cli math.integration PROPERTIES TIMEOUT 25)

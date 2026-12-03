add_executable(StratumEditorWidgetTests widget_tests.cpp)
stratum_target(StratumEditorWidgetTests)
target_include_directories(StratumEditorWidgetTests PRIVATE "${PROJECT_SOURCE_DIR}/UI/Editor/src")
add_test(NAME editor.widgets COMMAND StratumEditorWidgetTests)
if(STRATUM_RENDER_GPU_TESTS)
add_test(NAME editor.shell_smoke COMMAND "${CMAKE_COMMAND}"
    "-DEDITOR=$<TARGET_FILE:StratumEditor>" "-DOUT=${CMAKE_BINARY_DIR}/editor-tests/$<CONFIG>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke.cmake")
set_tests_properties(editor.shell_smoke PROPERTIES LABELS gpu RUN_SERIAL TRUE TIMEOUT 60)
endif()

cmake_minimum_required(VERSION 3.25)
file(MAKE_DIRECTORY "${OUT}")
file(WRITE "${OUT}/config.json" "{\"schema\":1,\"log_dir\":\"logs\",\"log_level\":\"info\"}\n")
foreach(mode IN ITEMS lit unlit wireframe)
    execute_process(COMMAND "${EDITOR}" --frames 12 --vsync 0 --mode "${mode}" --config "${OUT}/config.json"
        WORKING_DIRECTORY "${OUT}" RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 15)
    file(WRITE "${OUT}/${mode}.log" "${stdout}\n${stderr}")
    if(NOT result STREQUAL "0" OR NOT stdout MATCHES "Editor shell initialized" OR
        NOT stdout MATCHES "First frame pixels=" OR NOT stdout MATCHES "presented=12 swaps=12 errors=0")
        message(FATAL_ERROR "Editor shell ${mode} failed (${result})\n${stdout}\n${stderr}")
    endif()
endforeach()
message(STATUS "Editor shell submitted frames in three modes; interactive docking still requires desktop QA")

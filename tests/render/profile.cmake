cmake_minimum_required(VERSION 3.25)

function(run expected_pattern)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr TIMEOUT 12 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    if(NOT status STREQUAL "0" OR NOT stdout MATCHES "${expected_pattern}")
        message(FATAL_ERROR "Expected /${expected_pattern}/, received ${status}\n${stdout}\n${stderr}")
    endif()
    set(output "${stdout}" PARENT_SCOPE)
endfunction()

run("stratum.sample.counter" "${BIN}/StratumModuleInspector.exe" --profile headless)
if(output MATCHES "stratum.(platform.sdl|renderer|render.demo)")
    message(FATAL_ERROR "Headless plan includes a graphics module\n${output}")
endif()

run("KERNEL32.dll" "${DUMPBIN}" /dump /dependents "${BIN}/StratumRuntime.exe")
string(TOLOWER "${output}" lower)
if(lower MATCHES "(opengl32|sdl3|user32|gdi32)")
    message(FATAL_ERROR "Runtime imports graphics\n${output}")
endif()

if(EDITOR)
    run("[0-9]+[.] stratum.platform.sdl.*[0-9]+[.] stratum.renderer.*[0-9]+[.] stratum.render.demo"
        "${BIN}/StratumModuleInspector.exe" --profile editor)
    message(STATUS "${output}")
    foreach(asset IN ITEMS scene.vert scene.frag present.vert present.frag grid.vert grid.frag resolve.frag shadow.vert shadow.frag sky.frag)
        if(NOT EXISTS "${BIN}/assets/renderer/${asset}")
            message(FATAL_ERROR "Missing shader in output: ${asset}")
        endif()
    endforeach()
    run("KERNEL32.dll" "${DUMPBIN}" /dump /dependents "${BIN}/modules/StratumRenderer.dll")
    string(TOLOWER "${output}" lower)
    if(lower MATCHES "(opengl32|sdl3)")
        message(FATAL_ERROR "Renderer statically imports an OpenGL or SDL driver\n${output}")
    endif()
else()
    file(GLOB graphics "${BIN}/*Editor*" "${BIN}/*RenderLab*"
        "${BIN}/StratumVulkanPreview*" "${BIN}/modules/*Renderer*"
        "${BIN}/modules/*RenderDemo*" "${BIN}/modules/*PlatformSDL*"
        "${BIN}/assets/renderer" "${BIN}/assets/vulkan-preview")
    # This CPU-only policy test is intentionally built in the headless profile.
    # Exempt only its exact build products, never the broad *Editor* pattern.
    set(cpu_policy "${BIN}/StratumVulkanEditorPolicyTests")
    list(REMOVE_ITEM graphics "${cpu_policy}.exe" "${cpu_policy}.pdb" "${cpu_policy}.ilk")
    if(EXISTS "${cpu_policy}.exe")
        run("KERNEL32.dll" "${DUMPBIN}" /dump /dependents "${cpu_policy}.exe")
        string(TOLOWER "${output}" lower)
        if(lower MATCHES "(opengl32|sdl3|user32|gdi32|vulkan-1|dxgi|d3d[0-9]+)")
            message(FATAL_ERROR "Headless CPU policy test imports graphics\n${output}")
        endif()
    endif()
    if(graphics)
        message(FATAL_ERROR "Headless profile has graphics artifacts: ${graphics}")
    endif()
endif()

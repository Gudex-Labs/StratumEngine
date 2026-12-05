set(STRATUM_DEP_CACHE "${CMAKE_SOURCE_DIR}/.deps/cache" CACHE PATH "Verified dependency archives")
set(lock_file "${CMAKE_CURRENT_LIST_DIR}/dependencies.lock.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${lock_file}")
file(READ "${lock_file}" dependency_lock)

function(stratum_check_pin key)
    string(JSON filename GET "${dependency_lock}" "${key}" filename)
    string(JSON expected GET "${dependency_lock}" "${key}" sha256)
    set(path "${STRATUM_DEP_CACHE}/${filename}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Missing ${filename}. Run scripts/bootstrap.ps1 before configuring.")
    endif()
    file(SHA256 "${path}" actual)
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "SHA-256 mismatch for ${filename}: ${actual}")
    endif()
    set(pin_path "${path}" PARENT_SCOPE)
    set(pin_sha "${expected}" PARENT_SCOPE)
endfunction()

stratum_check_pin(json)
add_library(StratumJson INTERFACE)
target_include_directories(StratumJson SYSTEM INTERFACE "${STRATUM_DEP_CACHE}")

include(FetchContent)
function(stratum_add_materialx)
    stratum_check_pin(materialx)
    foreach(feature IN ITEMS JS PYTHON VIEWER GRAPH_EDITOR DOCS GEN_OSL GEN_MDL GEN_MSL
            RENDER RENDER_PLATFORMS OIIO OCIO TESTS BENCHMARK_TESTS SHARED_LIBS DATA_LIBRARY
            MONOLITHIC USE_CCACHE)
        set(MATERIALX_BUILD_${feature} OFF)
    endforeach()
    set(MATERIALX_BUILD_GEN_GLSL ON)
    FetchContent_Declare(MaterialX URL "${pin_path}" URL_HASH "SHA256=${pin_sha}"
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE EXCLUDE_FROM_ALL SYSTEM)
    FetchContent_MakeAvailable(MaterialX)
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        file(COPY "${materialx_SOURCE_DIR}/libraries/stdlib" "${materialx_SOURCE_DIR}/libraries/targets"
            DESTINATION "${CMAKE_BINARY_DIR}/bin/${config}/materialx/libraries")
        file(COPY "${materialx_SOURCE_DIR}/libraries/bxdf/standard_surface.mtlx"
            DESTINATION "${CMAKE_BINARY_DIR}/bin/${config}/materialx/libraries/bxdf")
        file(COPY "${materialx_SOURCE_DIR}/LICENSE" "${materialx_SOURCE_DIR}/THIRD-PARTY.md"
            DESTINATION "${CMAKE_BINARY_DIR}/bin/${config}/materialx")
    endforeach()
endfunction()
stratum_add_materialx()

function(stratum_add_directxtex)
    stratum_check_pin(directxtex)
    foreach(feature IN ITEMS BUILD_TOOLS BUILD_SHARED_LIBS BUILD_SAMPLE BUILD_DX11 BUILD_DX12
            BC_USE_OPENMP ENABLE_OPENEXR_SUPPORT ENABLE_LIBJPEG_SUPPORT ENABLE_LIBPNG_SUPPORT)
        set(${feature} OFF)
    endforeach()
    # The MSVC build uses the Windows SDK's DirectX headers and math headers.
    set(CMAKE_DISABLE_FIND_PACKAGE_directxmath ON)
    set(CMAKE_DISABLE_FIND_PACKAGE_directx-headers ON)
    FetchContent_Declare(DirectXTex URL "${pin_path}" URL_HASH "SHA256=${pin_sha}"
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE EXCLUDE_FROM_ALL SYSTEM)
    FetchContent_MakeAvailable(DirectXTex)
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        configure_file("${directxtex_SOURCE_DIR}/LICENSE" "${CMAKE_BINARY_DIR}/bin/${config}/licenses/DirectXTex.txt" COPYONLY)
    endforeach()
endfunction()

if(STRATUM_BUILD_EDITOR)
    stratum_add_directxtex()
    stratum_check_pin(sdl)
    foreach(option IN ITEMS SDL_SHARED SDL_TEST_LIBRARY SDL_TESTS SDL_EXAMPLES SDL_INSTALL
            SDL_AUDIO SDL_RENDER SDL_GPU SDL_CAMERA SDL_JOYSTICK SDL_HAPTIC SDL_HIDAPI SDL_SENSOR
            SDL_POWER SDL_DIALOG SDL_TRAY SDL_HIDAPI_LIBUSB SDL_LIBUDEV
            SDL_OPENGLES SDL_VULKAN SDL_DIRECTX SDL_XINPUT SDL_ASSEMBLY
            SDL_AVX SDL_AVX2 SDL_AVX512F SDL_DUMMYVIDEO SDL_OFFSCREEN)
        set(${option} OFF CACHE BOOL "Stratum restricted SDL feature set" FORCE)
    endforeach()
    set(SDL_OPENGL ON CACHE BOOL "OpenGL Core context for Renderer" FORCE)
    set(SDL_STATIC ON CACHE BOOL "SDL private to PlatformSDL" FORCE)
    FetchContent_Declare(SDL3 URL "${pin_path}" URL_HASH "SHA256=${pin_sha}"
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
    FetchContent_MakeAvailable(SDL3)
    target_compile_definitions(SDL3-static PRIVATE SDL_DISABLE_STB)
endif()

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

if(STRATUM_BUILD_EDITOR)
    stratum_check_pin(sdl)
    include(FetchContent)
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

cmake_minimum_required(VERSION 3.25)
project(AnnualCalendar LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "AnnualCalendar requires MSVC (use the CMake presets).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT: no VC++ redistributable needed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(project_options INTERFACE)
target_compile_options(project_options INTERFACE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)
target_compile_definitions(project_options INTERFACE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)

# Pure logic, no Win32 — unit-testable.
add_library(calendar_core STATIC
    src/calendar_model.cpp src/layout.cpp src/config_values.cpp src/wallpaper_fit.cpp)
target_include_directories(calendar_core PUBLIC src)
target_link_libraries(calendar_core PUBLIC project_options)

# --- HLSL shaders: compiled at build time by fxc into headers with bytecode arrays ---------------
get_filename_component(WINDOWS_KITS_ROOT
    "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" ABSOLUTE)
file(GLOB FXC_CANDIDATES "${WINDOWS_KITS_ROOT}/bin/*/x64/fxc.exe")
list(SORT FXC_CANDIDATES COMPARE NATURAL ORDER DESCENDING)  # newest SDK first
find_program(FXC_EXECUTABLE fxc
    HINTS "${WINDOWS_KITS_ROOT}/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64" ${FXC_CANDIDATES})
if(NOT FXC_EXECUTABLE)
    message(FATAL_ERROR "fxc.exe (Windows SDK shader compiler) not found")
endif()

set(SHADER_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")
set(SHADER_HEADERS)
function(add_shader name profile variable)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/${name}.hlsl")
    set(out "${SHADER_OUT_DIR}/${name}.h")
    add_custom_command(OUTPUT "${out}"
        COMMAND "${FXC_EXECUTABLE}" /nologo /WX /O3 /T ${profile} /E main /Vn ${variable} /Fh "${out}" "${src}"
        DEPENDS "${src}"
        COMMENT "fxc ${name}.hlsl"
        VERBATIM)
    set(SHADER_HEADERS ${SHADER_HEADERS} "${out}" PARENT_SCOPE)
endfunction()
# Shader model 4.0 so feature-level 10.x GPUs work too.
add_shader(glass_vs vs_4_0 g_GlassVS)
add_shader(glass_ps ps_4_0 g_GlassPS)

# --- The widget ------------------------------------------------------------------------------------
add_executable(AnnualCalendar WIN32
    src/main.cpp
    src/app_host.cpp
    src/app_window.cpp
    src/autostart.cpp
    src/config.cpp
    src/desktop_pin.cpp
    src/renderer.cpp
    src/tray.cpp
    src/wallpaper.cpp
    src/app.manifest
    src/shaders/glass_vs.hlsl
    src/shaders/glass_ps.hlsl
    ${SHADER_HEADERS})
# Keep VS from trying to compile the .hlsl files itself — the custom commands above do it.
set_source_files_properties(src/shaders/glass_vs.hlsl src/shaders/glass_ps.hlsl PROPERTIES HEADER_FILE_ONLY ON)
target_include_directories(AnnualCalendar PRIVATE "${SHADER_OUT_DIR}")
target_link_libraries(AnnualCalendar PRIVATE
    calendar_core d3d11 dxgi dcomp d2d1 dwrite shcore wtsapi32 windowscodecs)

enable_testing()
add_executable(calendar_tests tests/test_main.cpp)
target_link_libraries(calendar_tests PRIVATE calendar_core)
add_test(NAME calendar_tests COMMAND calendar_tests)

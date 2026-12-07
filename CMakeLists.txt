cmake_minimum_required(VERSION 3.16)
project(SolarSystem VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(SOLAR_BUILD_TESTS "Build the scene-math self-test executable" ON)

# -----------------------------------------------------------------------------
# Dependencies
#   * GLFW, GLM and stb are downloaded by FetchContent as release/commit
#     tarballs (no git needed, versions pinned).
#   * GLAD is a code generator: its generated OpenGL 3.3 core loader is plain
#     C source and is committed in external/glad (nothing to download).
# -----------------------------------------------------------------------------
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW) # use extraction time as file timestamps
endif()

set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
# X11 only on Linux: runs natively on X11 and through XWayland on Wayland
# desktops, and avoids the extra Wayland/xkbcommon development packages.
set(GLFW_BUILD_WAYLAND  OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS     OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL   OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz)
FetchContent_Declare(glm
    URL https://github.com/g-truc/glm/archive/refs/tags/1.0.1.tar.gz)
FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/6b5799bae8a1fe3792691ef4b72ae26434c3e799.tar.gz)
FetchContent_MakeAvailable(glfw glm stb)

# GLAD (generated, committed)
add_library(glad STATIC external/glad/src/glad.c)
target_include_directories(glad PUBLIC external/glad/include)
target_link_libraries(glad PUBLIC ${CMAKE_DL_LIBS})

# stb is header-only; the implementations are compiled in Texture.cpp / main.cpp
add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR}) # no /W4 noise from stb

# -----------------------------------------------------------------------------
# Project targets
# -----------------------------------------------------------------------------
function(solar_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Everything except main() lives in a library so the self-test can link it.
add_library(solar_core STATIC
    src/Camera.cpp
    src/Mesh.cpp
    src/Planet.cpp
    src/Shader.cpp
    src/ShadowMap.cpp
    src/SolarSystem.cpp
    src/Texture.cpp)
target_include_directories(solar_core PUBLIC src)
target_link_libraries(solar_core PUBLIC glad glm::glm stb)
target_compile_definitions(solar_core PUBLIC GLM_FORCE_SILENT_WARNINGS)
solar_warnings(solar_core)

add_executable(SolarSystem src/main.cpp)
target_link_libraries(SolarSystem PRIVATE solar_core glfw)
# Fallback location of shaders/ and assets/ when the program is started from
# another working directory (e.g. build/Release on Windows).
target_compile_definitions(SolarSystem PRIVATE SOLAR_RESOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
solar_warnings(SolarSystem)
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT SolarSystem)
set_target_properties(SolarSystem PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(SOLAR_BUILD_TESTS)
    enable_testing()
    add_executable(SolarSystemTests tests/test_scene.cpp)
    target_link_libraries(SolarSystemTests PRIVATE solar_core)
    solar_warnings(SolarSystemTests)
    add_test(NAME scene_math COMMAND SolarSystemTests)
endif()

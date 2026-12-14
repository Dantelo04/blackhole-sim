cmake_minimum_required(VERSION 3.16)
project(BlackHoleSim LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(TP ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

# ---------------------------------------------------------------- GLFW (vendored)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND  OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/glfw ${CMAKE_BINARY_DIR}/glfw EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------- GLAD (OpenGL 4.3 core loader)
add_library(glad STATIC ${TP}/glad/src/glad.c)
target_include_directories(glad PUBLIC ${TP}/glad/include)

# ---------------------------------------------------------------- Dear ImGui
add_library(imgui STATIC
  ${TP}/imgui/imgui.cpp
  ${TP}/imgui/imgui_draw.cpp
  ${TP}/imgui/imgui_tables.cpp
  ${TP}/imgui/imgui_widgets.cpp
  ${TP}/imgui/backends/imgui_impl_glfw.cpp
  ${TP}/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${TP}/imgui ${TP}/imgui/backends)
target_link_libraries(imgui PUBLIC glfw)

# ---------------------------------------------------------------- The simulator
add_executable(BlackHoleSim
  src/main.cpp
  src/gfx.cpp
  src/renderer.cpp
  src/sim.cpp
  src/ui.cpp)
target_include_directories(BlackHoleSim PRIVATE src ${TP}/glm)
target_link_libraries(BlackHoleSim PRIVATE glfw glad imgui)
target_compile_definitions(BlackHoleSim PRIVATE
  GLM_FORCE_RADIANS
  BH_SOURCE_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")

find_package(OpenMP)
if(OpenMP_CXX_FOUND)
  target_link_libraries(BlackHoleSim PRIVATE OpenMP::OpenMP_CXX)
endif()

if(MSVC)
  target_compile_options(BlackHoleSim PRIVATE /W3 /utf-8 /MP /fp:fast)
  target_compile_definitions(BlackHoleSim PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX _USE_MATH_DEFINES)
  set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT BlackHoleSim)
  set_target_properties(BlackHoleSim PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:BlackHoleSim>")
else()
  target_compile_options(BlackHoleSim PRIVATE -Wall -Wextra -Wno-unused-parameter $<$<CONFIG:Release>:-O2>)
endif()

# Copy shaders next to the executable on every build so the build folder is self-contained.
add_custom_target(copy_shaders ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:BlackHoleSim>/shaders
  COMMENT "Copying shaders")
add_dependencies(copy_shaders BlackHoleSim)

cmake_minimum_required(VERSION 3.20)
project(AssaultCubeDMA LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_library(imgui STATIC
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_widgets.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_impl_win32.cpp
    imgui/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC imgui)
target_link_libraries(imgui PUBLIC d3d11 dxgi d3dcompiler dxguid dwmapi imm32 gdi32 user32)

# Everything that does not need the DMA device or a window.
add_library(core STATIC
    src/game.cpp
    src/aim.cpp
    src/modifiers.cpp
    src/session.cpp
    src/settings.cpp
    src/esp.cpp
)
target_include_directories(core PUBLIC src)
target_link_libraries(core PUBLIC imgui)

add_executable(AssaultCube-DMA WIN32
    src/main.cpp
    src/menu.cpp
    src/fuser.cpp
    src/worker.cpp
)
target_link_libraries(AssaultCube-DMA PRIVATE core shell32)

add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE core)

# Runs a real AssaultCube on this PC. Built here, run by hand.
add_executable(live_test tests/live_test.cpp src/menu.cpp)
target_link_libraries(live_test PRIVATE core)

if(MSVC)
    target_compile_options(core PUBLIC /utf-8)
else()
    target_link_options(AssaultCube-DMA PRIVATE -municode -static)
    target_link_options(core_tests PRIVATE -static)
    target_link_options(live_test PRIVATE -municode -static)
endif()

add_custom_command(TARGET AssaultCube-DMA POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime" "$<TARGET_FILE_DIR:AssaultCube-DMA>/runtime"
)

enable_testing()
add_test(NAME core COMMAND core_tests)

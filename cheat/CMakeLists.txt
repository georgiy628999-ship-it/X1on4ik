cmake_minimum_required(VERSION 3.22.1)
project(x1on4ik_free)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(IMGUI_CPP ${SRC}/includes/draw/ImGui)
set(IMGUI_HDR ${SRC}/includes/internal/ImGui)

set(IMGUI_SRC
    ${IMGUI_CPP}/imgui.cpp
    ${IMGUI_CPP}/imgui_draw.cpp
    ${IMGUI_CPP}/imgui_tables.cpp
    ${IMGUI_CPP}/imgui_widgets.cpp
    ${IMGUI_CPP}/backends/imgui_impl_opengl3.cpp
)

file(GLOB_RECURSE SRC_CPP
    ${SRC}/core/*.cpp
    ${SRC}/func/*.cpp
    ${SRC}/game/*.cpp
    ${SRC}/internal/*.cpp
    ${SRC}/platform/*.cpp
    ${SRC}/ui_new/*.cpp
)

add_library(x1on4ik_free SHARED
    ${SRC_CPP}
    ${IMGUI_SRC}
)

target_include_directories(x1on4ik_free PRIVATE
    ${SRC}
    ${SRC}/includes
    ${SRC}/includes/draw
    ${SRC}/includes/draw/ImGui
    ${SRC}/includes/draw/ImGui/backends
    ${SRC}/includes/internal
    ${SRC}/includes/internal/ImGui
    ${SRC}/includes/internal/ImGui/backends
    ${SRC}/includes/fonts
    ${SRC}/includes/fonts/menu
    ${SRC}/includes/fonts/esp
    ${IMGUI_HDR}
    ${IMGUI_HDR}/backends
)

target_link_libraries(x1on4ik_free
    EGL
    GLESv3
    android
    log
    dl
)

target_compile_options(x1on4ik_free PRIVATE -O2 -fvisibility=hidden)

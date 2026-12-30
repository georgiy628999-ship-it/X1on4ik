cmake_minimum_required(VERSION 3.22.1)
project(x1on4ik_free)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(IMGUI ${SRC}/includes/draw/ImGui)

set(IMGUI_SRC
    ${IMGUI}/imgui.cpp
    ${IMGUI}/imgui_draw.cpp
    ${IMGUI}/imgui_tables.cpp
    ${IMGUI}/imgui_widgets.cpp
    ${IMGUI}/backends/imgui_impl_opengl3.cpp
)

add_library(x1on4ik_free SHARED
    ${SRC}/internal/main_internal.cpp
    ${SRC}/internal/il2cpp_vis.cpp
    ${SRC}/internal/plt_hook.cpp
    ${SRC}/game/ext_game.cpp
    ${SRC}/game/net_world.cpp
    ${SRC}/game/player_reader.cpp
    ${SRC}/func/draw_grenades.cpp
    ${SRC}/func/draw_hits.cpp
    ${SRC}/func/draw_players.cpp
    ${SRC}/func/draw_tracers.cpp
    ${SRC}/func/draw_world.cpp
    ${SRC}/func/esp_config.cpp
    ${SRC}/func/renderer.cpp
    ${SRC}/func/native_third_person.cpp
    ${SRC}/core/projection.cpp
    ${SRC}/platform/ext_memory.cpp
    ${SRC}/ui_new/bar.cpp
    ${SRC}/ui_new/menu.cpp
    ${IMGUI_SRC}
)

# widgets и theme — подтягиваем все .cpp из этих папок
file(GLOB UI_WIDGETS ${SRC}/ui_new/widgets/*.cpp)
file(GLOB UI_THEME ${SRC}/ui_new/theme/*.cpp)
target_sources(x1on4ik_free PRIVATE ${UI_WIDGETS} ${UI_THEME})

target_include_directories(x1on4ik_free PRIVATE
    ${SRC}
    ${SRC}/includes
    ${SRC}/includes/draw
    ${SRC}/includes/draw/ImGui
    ${SRC}/includes/draw/ImGui/backends
    ${SRC}/includes/draw/ImGui/backends/..
    ${SRC}/includes/fonts
)

target_link_libraries(x1on4ik_free
    EGL
    GLESv3
    android
    log
    dl
)

target_compile_options(x1on4ik_free PRIVATE -O2 -fvisibility=hidden)

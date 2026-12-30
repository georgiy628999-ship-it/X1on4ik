cmake_minimum_required(VERSION 3.22.1)
project(x1on4ik_free)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(IMGUI_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
set(SHADOW_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/shadowhook)

add_subdirectory(${SHADOW_DIR} shadowhook_build)

set(IMGUI_SRC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

add_library(x1on4ik_free SHARED
    main.cpp
    ${IMGUI_SRC}
    platform/log.cpp
    platform/module.cpp
    platform/clipboard.cpp
    platform/touch_input.cpp
    platform/module_hide.cpp
    game/camera_fx.cpp
    game/hit_feed.cpp
    game/hit_sound.cpp
    game/misc_features.cpp
    game/movement.cpp
    game/shot_probe.cpp
    game/penetration.cpp
    game/grenades.cpp
    game/view_effects.cpp
    game/camera_effects.cpp
    game/aim_runtime.cpp
    game/third_person_runtime.cpp
    game/anti_aim_runtime.cpp
    game/bypass_runtime.cpp
    game/weapon_names.cpp
    game/unity_api.cpp
    game/skin_hook.cpp
    game/character_skin.cpp
    game/chams_unity.cpp
    game/trigger_unity.cpp
    game/world_source.cpp
    esp/esp_config.cpp
    esp/overlay_fx.cpp
    esp/postfx.cpp
    esp/renderer.cpp
    esp/world_fx.cpp
    ui/x1on4ik_free/menu.cpp
    ui/x1on4ik_free/bind.cpp
    ui/x1on4ik_free/aim_bind.cpp
    ui/x1on4ik_free/third_bind.cpp
    ui/x1on4ik_free/trigger_bind.cpp
    ui/x1on4ik_free/chams_bind.cpp
)

target_include_directories(x1on4ik_free PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${SHADOW_DIR}/include
)

target_link_libraries(x1on4ik_free
    shadowhook
    EGL
    GLESv3
    android
    log
    dl
)

target_compile_options(x1on4ik_free PRIVATE -O2)

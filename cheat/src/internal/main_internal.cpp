
// ================================================================================
// Сурс взят из бота @imguisource_bot
// Подпишись на ImGui Source: t.me/ImGui_Source_FIXNEY
// Подпишись на shit src 🧨: t.me/il2cpp_src
// ================================================================================

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <unistd.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/input.h>

#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include "ImGui/backends/imgui_impl_opengl3.h"
#include "fonts/menu/herokid_semibold_wide.h"
#include "fonts/menu/herokid_regular.h"

namespace font_assets {
#include "fonts/esp/esp.h"
}  // namespace font_assets

#include "../func/esp_config.h"
#include "../func/renderer.h"
#include "../game/ext_game.h"
#include "../platform/log.h"
#include "../ui_new/bar.hpp"
#include "../ui_new/cfg.hpp"
#include "../ui_new/menu.hpp"
#include "../ui_new/theme/theme.hpp"
#include "il2cpp_vis.h"
#include "plt_hook.h"

// Globals expected by ui_new and esp
ImFont* fontBold = nullptr;
ImFont* fontMedium = nullptr;
ImFont* fontDesc = nullptr;
ImFont* espFont = nullptr;
ImGuiWindow* g_window = nullptr;

namespace {

using EglSwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);
using AInputQueueGetEventFn = int32_t (*)(AInputQueue*, AInputEvent**);

EglSwapBuffersFn g_orig_eglSwapBuffers = nullptr;
AInputQueueGetEventFn g_orig_getEvent = nullptr;

std::atomic<bool> g_input_queue_seen{false};
std::atomic<bool> g_imgui_wants_mouse{false};
std::atomic<bool> g_touch_down{false};
std::atomic<float> g_touch_x{0.0f};
std::atomic<float> g_touch_y{0.0f};

bool g_imgui_inited = false;
esp::VisualsConfig g_visuals_cfg;
game::ExtGame g_game;
std::chrono::steady_clock::time_point g_last_frame;

uint64_t steady_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void init_imgui_internal(float w, float h) {
    if (g_imgui_inited) return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplOpenGL3_Init("#version 300 es");

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(w, h);

    ImFontConfig font_cfg;
    font_cfg.FontDataOwnedByAtlas = false;

    fontBold = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(herokid_semibold_wide), sizeof(herokid_semibold_wide),
        32.0f, &font_cfg, io.Fonts->GetGlyphRangesCyrillic());
    fontMedium = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(herokid_regular), sizeof(herokid_regular),
        28.0f, &font_cfg, io.Fonts->GetGlyphRangesCyrillic());
    fontDesc = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(herokid_regular), sizeof(herokid_regular),
        22.0f, &font_cfg, io.Fonts->GetGlyphRangesCyrillic());
    espFont = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(font_assets::esp), sizeof(font_assets::esp), 18.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());

    ImGui::GetStyle().ScaleAllSizes(3.0f);

    esp::apply_defaults(g_visuals_cfg);
    internal_il2cpp::init();

    game::ExternalOffsets off;
    off.yjf_typeinfo_rva = 0xD048D30;
    off.camera_typeinfo_rva = 0xD0310F8;
    off.steam_audio_typeinfo_rva = 0xD03C980;
    off.steam_audio_camera_offset = 0x108;
    off.camera_view_offset = 0x70;
    off.camera_proj_offset = 0xB0;

    g_game.set_self_mode(true);
    g_game.set_offsets(off);
    g_game.set_visibility_fn(internal_il2cpp::is_line_clear);

    g_last_frame = std::chrono::steady_clock::now();
    g_imgui_inited = true;
    LOGI("Internal ImGui initialized (%.0fx%.0f)", w, h);
}

int32_t hook_AInputQueue_getEvent(AInputQueue* queue, AInputEvent** out_event) {
    const int32_t res = g_orig_getEvent(queue, out_event);
    if (res < 0 || !out_event || !*out_event) return res;

    AInputEvent* ev = *out_event;
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_MOTION) {
        g_input_queue_seen.store(true, std::memory_order_relaxed);
        const int32_t action = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK;
        const float x = AMotionEvent_getX(ev, 0);
        const float y = AMotionEvent_getY(ev, 0);
        g_touch_x.store(x, std::memory_order_relaxed);
        g_touch_y.store(y, std::memory_order_relaxed);
        if (action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_MOVE) {
            g_touch_down.store(true, std::memory_order_relaxed);
        } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
            g_touch_down.store(false, std::memory_order_relaxed);
        }

        if (g_imgui_wants_mouse.load(std::memory_order_relaxed)) {
            AInputQueue_finishEvent(queue, ev, 1);
            return -1;
        }
    }
    return res;
}

EGLBoolean hook_eglSwapBuffers(EGLDisplay dpy, EGLSurface surf) {
    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
    if (w <= 0 || h <= 0) {
        return g_orig_eglSwapBuffers(dpy, surf);
    }

    const float fw = static_cast<float>(w);
    const float fh = static_cast<float>(h);
    g_sw = fw;
    g_sh = fh;

    init_imgui_internal(fw, fh);

    const auto tp_now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(tp_now - g_last_frame).count();
    g_last_frame = tp_now;
    if (dt <= 0.0f || dt > 0.25f) dt = 0.016f;

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(fw, fh);
    io.DeltaTime = dt;

    if (g_input_queue_seen.load(std::memory_order_relaxed)) {
        io.AddMousePosEvent(g_touch_x.load(std::memory_order_relaxed),
                            g_touch_y.load(std::memory_order_relaxed));
        io.AddMouseButtonEvent(0, g_touch_down.load(std::memory_order_relaxed));
    } else {
        bool down = false;
        float tx = 0.0f, ty = 0.0f;
        if (internal_il2cpp::poll_unity_touch(fh, down, tx, ty)) {
            io.AddMousePosEvent(tx, ty);
            io.AddMouseButtonEvent(0, down);
        }
    }

    const uint64_t now = steady_ms();
    game::ExtGame::sync_visual_config(g_visuals_cfg);
    g_game.set_skeleton_enabled(cfg::esp::skeleton);

    game::AimConfig aim_cfg;
    aim_cfg.enabled = cfg::aim::enabled;
    aim_cfg.visible_check = cfg::aim::visible_check;
    aim_cfg.bone = cfg::aim::bone;
    aim_cfg.fov_px = cfg::aim::fov_radius;
    aim_cfg.max_distance_m = cfg::esp::range;
    aim_cfg.smooth = 100.0f / std::clamp(cfg::aim::speed, 5.0f, 100.0f);
    aim_cfg.allies = false;
    g_game.set_aim_config(aim_cfg);

    game::TpConfig tp_cfg;
    tp_cfg.enabled = cfg::tp::enabled;
    tp_cfg.distance = cfg::tp::distance;
    tp_cfg.height = cfg::tp::height;
    tp_cfg.shoulder = cfg::tp::shoulder;
    g_game.set_tp_config(tp_cfg);

    game::TriggerConfig trig_cfg;
    trig_cfg.enabled = cfg::trigger::enabled;
    trig_cfg.fov_px = cfg::trigger::fov_radius;
    trig_cfg.visible_check = cfg::trigger::visible_check;
    trig_cfg.allies = cfg::trigger::allies;
    trig_cfg.min_delay_ms = cfg::trigger::min_delay_ms;
    trig_cfg.max_delay_ms = cfg::trigger::max_delay_ms;
    trig_cfg.hold_ms = cfg::trigger::hold_ms;
    trig_cfg.max_distance_m = cfg::esp::range;
    g_game.set_trigger_config(trig_cfg);
    g_game.tick(fw, fh, now, false);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();

    if (ImDrawList* bg = ImGui::GetBackgroundDrawList()) {
        esp::render(bg, ImVec2(fw, fh), now, g_visuals_cfg, g_game.snapshots());
        if (cfg::aim::crosshair) {
            const ImVec2 c(fw * 0.5f, fh * 0.5f);
            bg->AddLine({c.x - 8.f, c.y}, {c.x + 8.f, c.y}, IM_COL32(255, 255, 255, 220), 1.5f);
            bg->AddLine({c.x, c.y - 8.f}, {c.x, c.y + 8.f}, IM_COL32(255, 255, 255, 220), 1.5f);
        }
        if (cfg::aim::fov_circle) {
            const ImVec2 c(fw * 0.5f, fh * 0.5f);
            bg->AddCircle(c, cfg::aim::fov_radius, ImGui::ColorConvertFloat4ToU32(cfg::aim::fov_col), 64, 1.5f);
        }
        if (cfg::aim::enabled && g_game.aim_target().valid) {
            const ImVec2 c(fw * 0.5f, fh * 0.5f);
            const ImVec2 t(g_game.aim_target().screen.x, g_game.aim_target().screen.y);
            bg->AddLine(c, t, IM_COL32(255, 90, 120, 200), 1.2f);
            bg->AddCircleFilled(t, 4.0f, IM_COL32(255, 90, 120, 230));
        }
    }

    ui::menu::render();
    g_imgui_wants_mouse.store(io.WantCaptureMouse, std::memory_order_relaxed);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    return g_orig_eglSwapBuffers(dpy, surf);
}

void internal_entry_thread() {
    LOGI("library.so internal entry started (pid=%d)", static_cast<int>(::getpid()));

    for (int i = 0; i < 300; ++i) {
        if (internal_hook::hook_plt("libunity.so", "eglSwapBuffers",
                                    reinterpret_cast<void*>(hook_eglSwapBuffers),
                                    reinterpret_cast<void**>(&g_orig_eglSwapBuffers))) {
            LOGI("Hooked eglSwapBuffers in libunity.so");
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    if (internal_hook::hook_plt("libunity.so", "AInputQueue_getEvent",
                                reinterpret_cast<void*>(hook_AInputQueue_getEvent),
                                reinterpret_cast<void**>(&g_orig_getEvent))) {
        LOGI("Hooked AInputQueue_getEvent in libunity.so");
    }
}

__attribute__((constructor))
void on_library_load() {
    std::thread(internal_entry_thread).detach();
}

}  // namespace

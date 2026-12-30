
// ================================================================================
// ==================================================
//  Bot:     t.me/imguisource_bot
//  Channel: t.me/ImGui_Source_FIXNEY (ImGui Source)
//  Channel: t.me/il2cpp_src (shit src 🧨)
// ==================================================
// ================================================================================

#include "il2cpp_vis.h"

#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <link.h>

#include "../platform/log.h"

namespace internal_il2cpp {

namespace {

struct RaycastHit {
    esp::Vec3 point;
    esp::Vec3 normal;
    uint32_t face_id;
    float distance;
    float uv_x;
    float uv_y;
    int32_t collider;
};

struct Ray {
    esp::Vec3 origin;
    esp::Vec3 direction;
};

using DomainGetFn = void* (*)();
using ThreadAttachFn = void* (*)(void*);
using ResolveIcallFn = void* (*)(const char*);

using LinecastInjectedFn = bool (*)(const esp::Vec3& start, const esp::Vec3& end, RaycastHit& hit,
                                    int32_t layer_mask, int32_t query_trigger_interaction);
using DefaultPhysicsSceneFn = void (*)(int32_t* out_scene);
using SceneRaycastTestFn = bool (*)(int32_t* scene, const Ray& ray, float max_dist,
                                    int32_t layer_mask, int32_t query_trigger_interaction);
using GetMouseButtonFn = bool (*)(int32_t button);
using GetMousePosFn = void (*)(esp::Vec3* out_pos);

DomainGetFn g_domain_get = nullptr;
ThreadAttachFn g_thread_attach = nullptr;
ResolveIcallFn g_resolve_icall = nullptr;

LinecastInjectedFn g_linecast = nullptr;
DefaultPhysicsSceneFn g_default_scene = nullptr;
SceneRaycastTestFn g_scene_raycast_test = nullptr;
GetMouseButtonFn g_get_mouse_btn = nullptr;
GetMousePosFn g_get_mouse_pos = nullptr;

bool g_inited = false;
thread_local bool g_attached = false;

uintptr_t find_loaded_module(const char* substr) {
    struct Ctx { const char* sub; uintptr_t base; } ctx{substr, 0};
    dl_iterate_phdr([](struct dl_phdr_info* info, size_t, void* data) -> int {
        auto* c = static_cast<Ctx*>(data);
        if (info && info->dlpi_name && std::strstr(info->dlpi_name, c->sub)) {
            c->base = static_cast<uintptr_t>(info->dlpi_addr);
            return 1;
        }
        return 0;
    }, &ctx);
    return ctx.base;
}

}  // namespace

bool init() {
    if (g_inited) return g_resolve_icall != nullptr;
    g_inited = true;

    void* h_il2cpp = ::dlopen("libil2cpp.so", RTLD_NOLOAD);
    void* h_unity = ::dlopen("libunity.so", RTLD_NOLOAD);

    auto sym = [&](const char* name) -> void* {
        void* p = h_il2cpp ? ::dlsym(h_il2cpp, name) : nullptr;
        if (!p && h_unity) p = ::dlsym(h_unity, name);
        if (!p) p = ::dlsym(RTLD_DEFAULT, name);
        return p;
    };

    g_domain_get = reinterpret_cast<DomainGetFn>(sym("il2cpp_domain_get"));
    g_thread_attach = reinterpret_cast<ThreadAttachFn>(sym("il2cpp_thread_attach"));
    g_resolve_icall = reinterpret_cast<ResolveIcallFn>(sym("il2cpp_resolve_icall"));

    if (!g_domain_get || !g_thread_attach || !g_resolve_icall) {
        uintptr_t base = find_loaded_module("libil2cpp.so");
        if (!base) base = find_loaded_module("libunity.so");
        if (base) {
            if (!g_domain_get)    g_domain_get = reinterpret_cast<DomainGetFn>(base + 0x68FBCB0);
            if (!g_thread_attach) g_thread_attach = reinterpret_cast<ThreadAttachFn>(base + 0x68FF730);
            if (!g_resolve_icall) g_resolve_icall = reinterpret_cast<ResolveIcallFn>(base + 0x691F478);
        }
    }

    if (!g_resolve_icall) {
        LOGW("il2cpp_vis: il2cpp_resolve_icall not found");
        return false;
    }

    ensure_thread_attached();

    g_linecast = reinterpret_cast<LinecastInjectedFn>(g_resolve_icall(
        "UnityEngine.Physics::Linecast_Injected(UnityEngine.Vector3&,UnityEngine.Vector3&,UnityEngine.RaycastHit&,System.Int32,UnityEngine.QueryTriggerInteraction)"));
    if (!g_linecast) {
        g_default_scene = reinterpret_cast<DefaultPhysicsSceneFn>(g_resolve_icall(
            "UnityEngine.Physics::get_defaultPhysicsScene_Injected(UnityEngine.PhysicsScene&)"));
        g_scene_raycast_test = reinterpret_cast<SceneRaycastTestFn>(g_resolve_icall(
            "UnityEngine.PhysicsScene::Internal_RaycastTest_Injected(UnityEngine.PhysicsScene&,UnityEngine.Ray&,System.Single,System.Int32,UnityEngine.QueryTriggerInteraction)"));
    }

    g_get_mouse_btn = reinterpret_cast<GetMouseButtonFn>(g_resolve_icall(
        "UnityEngine.Input::GetMouseButton(System.Int32)"));
    g_get_mouse_pos = reinterpret_cast<GetMousePosFn>(g_resolve_icall(
        "UnityEngine.Input::GetMousePosition_Injected(UnityEngine.Vector3&)"));

    LOGI("il2cpp_vis: linecast=%p scene_ray=%p mouse_btn=%p mouse_pos=%p",
         reinterpret_cast<void*>(g_linecast),
         reinterpret_cast<void*>(g_scene_raycast_test),
         reinterpret_cast<void*>(g_get_mouse_btn),
         reinterpret_cast<void*>(g_get_mouse_pos));
    return true;
}

void ensure_thread_attached() {
    if (g_attached || !g_domain_get || !g_thread_attach) return;
    void* dom = g_domain_get();
    if (dom) {
        g_thread_attach(dom);
        g_attached = true;
    }
}

bool is_line_clear(const esp::Vec3& from, const esp::Vec3& to) {
    if (!g_linecast && (!g_default_scene || !g_scene_raycast_test)) return true;
    ensure_thread_attached();

    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = to.z - from.z;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist <= 0.35f || !std::isfinite(dist)) return true;

    const float inv = 1.0f / dist;
    const float stop_dist = dist - 0.25f;  // stop just before target's head collider
    const esp::Vec3 end{from.x + dx * inv * stop_dist,
                        from.y + dy * inv * stop_dist,
                        from.z + dz * inv * stop_dist};

    constexpr int32_t kDefaultLayerMask = 1;       // Layer 0 (Default / map walls)
    constexpr int32_t kIgnoreTriggers = 1;         // QueryTriggerInteraction.Ignore

    if (g_linecast) {
        RaycastHit hit{};
        return !g_linecast(from, end, hit, kDefaultLayerMask, kIgnoreTriggers);
    }

    int32_t scene = 0;
    g_default_scene(&scene);
    Ray ray{from, {dx * inv, dy * inv, dz * inv}};
    return !g_scene_raycast_test(&scene, ray, stop_dist, kDefaultLayerMask, kIgnoreTriggers);
}

bool poll_unity_touch(float screen_h, bool& out_down, float& out_x, float& out_y) {
    if (!g_get_mouse_btn || !g_get_mouse_pos) return false;
    ensure_thread_attached();
    out_down = g_get_mouse_btn(0);
    esp::Vec3 pos{};
    g_get_mouse_pos(&pos);
    out_x = pos.x;
    out_y = screen_h - pos.y;
    return true;
}

}  // namespace internal_il2cpp


// ================================================================================
// -----------------[ TELEGRAM SOURCE ]-----------------
// * BOT:     t.me/imguisource_bot
// * CHANNEL: t.me/ImGui_Source_FIXNEY (ImGui Source)
// * CH 2:    t.me/il2cpp_src (shit src 🧨)
// -----------------------------------------------------
// ================================================================================

#include "ext_game.h"

#include <cmath>
#include <cstring>

#include "../func/esp_config.h"
#include "../platform/log.h"
#include "../platform/obf.h"
#include "../ui_new/cfg.hpp"

namespace game {

namespace {

bool project_vp_matrix(const float m[16], float screen_w, float screen_h,
                       const esp::Vec3& world, esp::Vec3& out) {
    // Standard column-major Unity View-Projection matrix projection.
    const float w = m[3] * world.x + m[7] * world.y + m[11] * world.z + m[15];
    if (w < 0.01f || !std::isfinite(w)) {
        out = {0.f, 0.f, -1.f};
        return false;
    }
    const float x = m[0] * world.x + m[4] * world.y + m[8] * world.z + m[12];
    const float y = m[1] * world.x + m[5] * world.y + m[9] * world.z + m[13];

    const float ndc_x = x / w;
    const float ndc_y = y / w;

    // WorldToScreenFn expects Unity bottom-left origin; esp::project_point flips Y.
    out.x = (screen_w * 0.5f) * (1.0f + ndc_x);
    out.y = (screen_h * 0.5f) * (1.0f + ndc_y);
    out.z = w;
    return true;
}

float normalize_deg(float angle) {
    while (angle > 180.0f) angle -= 360.0f;
    while (angle < -180.0f) angle += 360.0f;
    return angle;
}

void build_skeleton_pose(const esp::WorldToScreenFn& w2s, float screen_h,
                         const esp::Vec3& feet, const esp::Vec3& head, const esp::Vec3& viewer_pos,
                         std::vector<esp::PreviewPoseSegment>& out) {
    const float h = std::clamp(head.y - feet.y, 0.9f, 2.3f);
    float rx = 1.0f, rz = 0.0f;
    const float vx = feet.x - viewer_pos.x;
    const float vz = feet.z - viewer_pos.z;
    const float vlen = std::sqrt(vx * vx + vz * vz);
    if (vlen > 0.01f) {
        rx = -vz / vlen;
        rz = vx / vlen;
    }

    auto pt = [&](float x_off, float y_frac, float z_off) -> esp::Vec3 {
        return {feet.x + rx * x_off, feet.y + h * y_frac, feet.z + rz * x_off + z_off};
    };

    const esp::Vec3 pelvis = pt(0.0f, 0.52f, 0.0f);
    const esp::Vec3 chest  = pt(0.0f, 0.78f, 0.0f);
    const esp::Vec3 neck   = pt(0.0f, 0.87f, 0.0f);
    const esp::Vec3 l_sh   = pt(-0.19f, 0.78f, 0.0f);
    const esp::Vec3 r_sh   = pt(0.19f, 0.78f, 0.0f);
    const esp::Vec3 l_elb  = pt(-0.23f, 0.62f, 0.0f);
    const esp::Vec3 r_elb  = pt(0.23f, 0.62f, 0.0f);
    const esp::Vec3 l_hand = pt(-0.22f, 0.47f, 0.0f);
    const esp::Vec3 r_hand = pt(0.22f, 0.47f, 0.0f);
    const esp::Vec3 l_hip  = pt(-0.10f, 0.50f, 0.0f);
    const esp::Vec3 r_hip  = pt(0.10f, 0.50f, 0.0f);
    const esp::Vec3 l_knee = pt(-0.11f, 0.27f, 0.0f);
    const esp::Vec3 r_knee = pt(0.11f, 0.27f, 0.0f);
    const esp::Vec3 l_foot = pt(-0.12f, 0.0f, 0.0f);
    const esp::Vec3 r_foot = pt(0.12f, 0.0f, 0.0f);

    const esp::Vec3 joints[16] = {
        head, neck, chest, pelvis,
        l_sh, l_elb, l_hand,
        r_sh, r_elb, r_hand,
        l_hip, l_knee, l_foot,
        r_hip, r_knee, r_foot
    };
    esp::Vec2 proj[16]{};
    bool ok[16]{};
    for (int i = 0; i < 16; ++i) {
        esp::Vec3 sp{};
        w2s(joints[i], sp);
        if (std::isfinite(sp.x) && std::isfinite(sp.y) && sp.z > 0.01f) {
            proj[i] = {sp.x, screen_h - sp.y};
            ok[i] = true;
        }
    }

    static constexpr uint8_t edges[][2] = {
        {0, 1}, {1, 2}, {2, 3},          // head -> neck -> chest -> pelvis
        {2, 4}, {4, 5}, {5, 6},          // left arm
        {2, 7}, {7, 8}, {8, 9},          // right arm
        {3, 10}, {10, 11}, {11, 12},     // left leg
        {3, 13}, {13, 14}, {14, 15}      // right leg
    };
    for (const auto& e : edges) {
        if (ok[e[0]] && ok[e[1]]) {
            out.push_back({proj[e[0]], proj[e[1]], e[0] == 0});
        }
    }
}

}  // namespace

ExtGame::ExtGame()
    : net_([this](uintptr_t addr, void* dst, size_t len) {
          return mem_.read_bytes(addr, dst, len);
      }),
      reader_(net_) {}

ExtGame::~ExtGame() {
    stop_async_scan();
}

// Full teardown of every cached pointer that only makes sense for one specific
// match/round instance: world, camera, local pawn and the aim transforms found
// off it. Previously only cached_world_ was reset on a detected stale world
// (frozen snapshot tick -> map/round changed), which left cached_camera_native_
// and the aim pitch/yaw transforms pointing at freed IL2CPP objects for the new
// match -- on the non-compacting heap that memory often still "reads valid", so
// ESP/aim silently kept working off dead pointers (or just stopped updating)
// until the user toggled a feature off/on, which happened to force a re-touch
// of some of this state. Doing the same full reset automatically here removes
// the need for that manual toggle on every second match.
void ExtGame::reset_match_state() {
    cached_world_ = 0;
    cached_camera_native_ = 0;
    cached_local_pawn_ = 0;
    local_boe_ = 0;
    aim_pitch_tf_ = 0;
    aim_yaw_tf_ = 0;
    tp_driver_ = 0;
    tp_offset_saved_ = false;
    tp_active_ = false;
    prev_aim_valid_ = false;
    trigger_holding_ = false;
    trigger_fire_at_ms_ = 0;
    trigger_release_at_ms_ = 0;
    empty_world_since_ms_ = 0;
    world_tick_tracking_ = false;
    scanned_world_.store(0, std::memory_order_relaxed);
    scanned_camera_.store(0, std::memory_order_relaxed);
}

bool ExtGame::read_view_matrix(float out_vp[16], esp::Vec3& out_cam_pos) const {
    if (!mem_.is_attached() || cached_camera_native_ == 0) return false;
    float v[16]{};
    float p[16]{};
    if (!mem_.read_bytes(cached_camera_native_ + offsets_.camera_view_offset, v, sizeof(v))) return false;
    if (!mem_.read_bytes(cached_camera_native_ + offsets_.camera_proj_offset, p, sizeof(p))) return false;

    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(v[i]) || !std::isfinite(p[i])) return false;
    }
    if (std::fabs(p[11]) < 0.5f || std::fabs(p[0]) < 0.05f || std::fabs(p[5]) < 0.05f) {
        return false;
    }

    // Column-major 4x4 matrix multiply: out_vp = P * V
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            out_vp[col * 4 + row] =
                p[0 * 4 + row] * v[col * 4 + 0] +
                p[1 * 4 + row] * v[col * 4 + 1] +
                p[2 * 4 + row] * v[col * 4 + 2] +
                p[3 * 4 + row] * v[col * 4 + 3];
        }
    }

    // Camera world position = -R^T * t from worldToCameraMatrix
    out_cam_pos.x = -(v[0] * v[12] + v[1] * v[13] + v[2] * v[14]);
    out_cam_pos.y = -(v[4] * v[12] + v[5] * v[13] + v[6] * v[14]);
    out_cam_pos.z = -(v[8] * v[12] + v[9] * v[13] + v[10] * v[14]);
    return true;
}

bool ExtGame::resolve_transform_access(uintptr_t managed_transform, uintptr_t& out_hierarchy, int32_t& out_index) const {
    if (!managed_transform) return false;
    uintptr_t native_tf = 0;
    if (!mem_.read(managed_transform + 0x10, native_tf) || native_tf < 0x10000) return false;

    auto try_pair = [&](uintptr_t h_off, uintptr_t i_off) -> bool {
        uintptr_t h = 0;
        int32_t idx = -1;
        if (!mem_.read(native_tf + h_off, h) || h < 0x10000) return false;
        if (!mem_.read(native_tf + i_off, idx) || idx < 0 || idx > 8192) return false;
        out_hierarchy = h;
        out_index = idx;
        return true;
    };

    // Standoff 2 Unity ARM64 stores hierarchy* at +0x28 and index at +0x30;
    // +0x38 is a self-pointer to +0x28 on this build, so check +0x28/+0x30 first.
    return try_pair(0x28, 0x30) || try_pair(0x38, 0x40);
}

esp::Vec3 ExtGame::read_transform_position(uintptr_t managed_transform) const {
    esp::Vec3 pos{};
    uintptr_t hierarchy = 0;
    int32_t index = -1;
    if (!resolve_transform_access(managed_transform, hierarchy, index)) return pos;

    uintptr_t local_transforms = 0;
    uintptr_t parent_indices = 0;
    if (!mem_.read(hierarchy + 0x18, local_transforms) || !local_transforms) return pos;
    if (!mem_.read(hierarchy + 0x20, parent_indices) || !parent_indices) return pos;

    struct alignas(16) TMatrix {
        float pos[4];
        float rot[4];
        float scale[4];
    };
    static_assert(sizeof(TMatrix) == 0x30, "TMatrix stride must be 0x30");

    TMatrix cur{};
    if (!mem_.read(local_transforms + static_cast<uintptr_t>(index) * sizeof(TMatrix), cur)) return pos;
    float res[3] = {cur.pos[0], cur.pos[1], cur.pos[2]};

    int32_t parent = -1;
    if (!mem_.read(parent_indices + static_cast<uintptr_t>(index) * sizeof(int32_t), parent)) {
        return {res[0], res[1], res[2]};
    }

    for (int depth = 0; depth < 64 && parent >= 0 && parent <= 8192; ++depth) {
        TMatrix pm{};
        if (!mem_.read(local_transforms + static_cast<uintptr_t>(parent) * sizeof(TMatrix), pm)) break;

        const float sx = res[0] * pm.scale[0];
        const float sy = res[1] * pm.scale[1];
        const float sz = res[2] * pm.scale[2];

        const float qx = pm.rot[0], qy = pm.rot[1], qz = pm.rot[2], qw = pm.rot[3];
        const float tx = 2.0f * (qy * sz - qz * sy);
        const float ty = 2.0f * (qz * sx - qx * sz);
        const float tz = 2.0f * (qx * sy - qy * sx);

        res[0] = pm.pos[0] + sx + qw * tx + (qy * tz - qz * ty);
        res[1] = pm.pos[1] + sy + qw * ty + (qz * tx - qx * tz);
        res[2] = pm.pos[2] + sz + qw * tz + (qx * ty - qy * tx);

        int32_t next_parent = -1;
        if (!mem_.read(parent_indices + static_cast<uintptr_t>(parent) * sizeof(int32_t), next_parent)) break;
        parent = next_parent;
    }

    if (!std::isfinite(res[0]) || !std::isfinite(res[1]) || !std::isfinite(res[2])) return {};
    return {res[0], res[1], res[2]};
}

void ExtGame::stop_async_scan() {
    scan_cancel_.store(true, std::memory_order_relaxed);
    if (scan_thread_.joinable()) {
        scan_thread_.join();
    }
    scan_running_.store(false, std::memory_order_relaxed);
}

void ExtGame::start_async_scan() {
    if (scan_running_.load(std::memory_order_acquire) || !mem_.is_attached()) return;
    if (scan_thread_.joinable()) {
        scan_thread_.join();
    }

    scan_cancel_.store(false, std::memory_order_relaxed);
    scan_running_.store(true, std::memory_order_release);

    const pid_t target_pid = mem_.pid();
    const uintptr_t base = mem_.module_base();
    const ExternalOffsets off = offsets_;
    const bool need_world = (cached_world_ == 0 && off.yjf_typeinfo_rva != 0);
    const bool need_cam = (cached_camera_native_ == 0 && off.camera_typeinfo_rva != 0);

    scan_thread_ = std::thread([this, target_pid, base, off, need_world, need_cam]() {
        platform::ExtMemory worker_mem;
        if (self_mode_) {
            if (!worker_mem.attach_self(OBF("libunity.so"))) {
                LOGW("Scan: attach_self(libunity.so) failed");
                scan_running_.store(false, std::memory_order_release);
                return;
            }
        } else if (!worker_mem.attach(package_name_, OBF("libunity.so")) &&
                   !worker_mem.attach(OBF("com.axlebolt.standoff2.huawei"), OBF("libunity.so"))) {
            LOGW("Scan: attach(%s) and huawei fallback both failed", OBF("com.axlebolt.standoff2"));
            scan_running_.store(false, std::memory_order_release);
            return;
        }
        if (worker_mem.pid() != target_pid) {
            LOGW("Scan: worker pid=%d != target pid=%d (stale/duplicate process), aborting scan", (int)worker_mem.pid(), (int)target_pid);
            scan_running_.store(false, std::memory_order_release);
            return;
        }

        net::NetReader worker_net([&worker_mem](uintptr_t addr, void* dst, size_t len) {
            return worker_mem.read_bytes(addr, dst, len);
        });

        if (need_world && !scan_cancel_.load(std::memory_order_relaxed)) {
            uintptr_t yjf_klass = 0;
            if (worker_mem.read(base + off.yjf_typeinfo_rva, yjf_klass) && yjf_klass != 0) {
                size_t checked = 0;
                const bool found = worker_mem.scan_u64_aligned_if(yjf_klass, [&](uintptr_t cand) {
                    if (scan_cancel_.load(std::memory_order_relaxed)) return true;
                    std::vector<uintptr_t> objs;
                    if (worker_net.all_objects(cand, objs) && !objs.empty()) {
                        scanned_world_.store(cand, std::memory_order_release);
                        LOGI("Found ClientWorld (yjf) = 0x%llx (%zu net objects)",
                             static_cast<unsigned long long>(cand), objs.size());
                        return true;
                    }
                    return false;
                }, &checked);
                if (!found) {
                    static uint32_t miss_cnt = 0;
                    if ((miss_cnt++ % 5) == 0) {
                        LOGI("Scan yjf: klass=0x%llx hits=%zu (no active net objects)",
                             static_cast<unsigned long long>(yjf_klass), checked);
                    }
                }
            } else {
                LOGW("Scan: read(base+0x%llx)=yjf_klass failed or ==0 (RVA likely stale for this build; re-dump with ua_dumper.py)", (unsigned long long)off.yjf_typeinfo_rva);
            }
        }

        if (need_cam && !scan_cancel_.load(std::memory_order_relaxed)) {
            uintptr_t cam_klass = 0;
            if (worker_mem.read(base + off.camera_typeinfo_rva, cam_klass) && cam_klass != 0) {
                constexpr size_t kMaxCams = 64;
                uintptr_t cands[kMaxCams]{};
                size_t count = 0;
                if (worker_mem.scan_u64_aligned(cam_klass, cands, kMaxCams, count)) {
                    for (size_t i = 0; i < count && !scan_cancel_.load(std::memory_order_relaxed); ++i) {
                        uintptr_t nat = 0;
                        if (!worker_mem.read(cands[i] + 0x10, nat) || nat == 0) continue;
                        float v[16]{}, p[16]{};
                        if (!worker_mem.read_bytes(nat + off.camera_view_offset, v, sizeof(v))) continue;
                        if (!worker_mem.read_bytes(nat + off.camera_proj_offset, p, sizeof(p))) continue;
                        bool ok = true;
                        for (int k = 0; k < 16; ++k) {
                            if (!std::isfinite(v[k]) || !std::isfinite(p[k])) { ok = false; break; }
                        }
                        if (ok && p[11] < -0.5f && std::fabs(p[0]) > 0.1f && std::fabs(p[5]) > 0.1f &&
                            (std::fabs(v[12]) > 0.01f || std::fabs(v[13]) > 0.01f || std::fabs(v[14]) > 0.01f)) {
                            scanned_camera_.store(nat, std::memory_order_release);
                            LOGI("Found MainCamera native = 0x%llx", static_cast<unsigned long long>(nat));
                            break;
                        }
                    }
                }
            } else {
                LOGW("Scan: read(base+0x%llx)=cam_klass failed or ==0 (RVA likely stale for this build)", (unsigned long long)off.camera_typeinfo_rva);
            }
        }

        scan_running_.store(false, std::memory_order_release);
    });
}

void ExtGame::tick(float screen_w, float screen_h, uint64_t now_ms, bool preview_if_unattached) {
    if (mem_.is_attached() && !mem_.is_process_alive()) {
        LOGW("Target process exited (pid=%d), detaching", static_cast<int>(mem_.pid()));
        stop_async_scan();
        reset_match_state();
        mem_.detach();
    }

    if (!mem_.is_attached()) {
        if (now_ms - last_attach_try_ms_ >= 1000) {
            last_attach_try_ms_ = now_ms;
            const bool attached = self_mode_
                ? mem_.attach_self(OBF("libunity.so"))
                : (mem_.attach(package_name_, OBF("libunity.so")) ||
                   mem_.attach(OBF("com.axlebolt.standoff2.huawei"), OBF("libunity.so")));
            if (attached) {
                LOGI("Attached to pid=%d, libunity.so=0x%llx",
                     static_cast<int>(mem_.pid()),
                     static_cast<unsigned long long>(mem_.module_base()));
                reset_match_state();
            }
        }
        if (preview_if_unattached) {
            publish_preview(screen_w, screen_h, now_ms);
        }
        return;
    }

    auto refresh_steam_audio_cam = [&]() {
        if (offsets_.steam_audio_typeinfo_rva == 0) return;
        uintptr_t sa_klass = 0, statics = 0, singleton = 0, main_cam = 0, nat = 0;
        if (mem_.read(mem_.module_base() + offsets_.steam_audio_typeinfo_rva, sa_klass) && sa_klass &&
            mem_.read(sa_klass + 0x118, statics) && statics &&
            mem_.read(statics, singleton) && singleton &&
            mem_.read(singleton + offsets_.steam_audio_camera_offset, main_cam) && main_cam &&
            mem_.read(main_cam + 0x10, nat) && nat && nat != cached_camera_native_) {
            cached_camera_native_ = nat;
            LOGI("Found MainCamera via SteamAudioManager = 0x%llx",
                 static_cast<unsigned long long>(cached_camera_native_));
        }
    };

    if (cached_camera_native_ == 0) {
        refresh_steam_audio_cam();
    }

    if (cached_world_ == 0) {
        const uintptr_t w = scanned_world_.exchange(0, std::memory_order_acquire);
        if (w != 0) {
            cached_world_ = w;
            world_tick_tracking_ = false;  // new instance: reset the liveness baseline
            refresh_steam_audio_cam();
        }
    }
    if (cached_camera_native_ == 0) {
        const uintptr_t c = scanned_camera_.exchange(0, std::memory_order_acquire);
        if (c != 0) cached_camera_native_ = c;
    }

    if (cached_world_ == 0 || cached_camera_native_ == 0) {
        if (!scan_running_.load(std::memory_order_acquire) && (now_ms - last_scan_try_ms_ >= 2000)) {
            last_scan_try_ms_ = now_ms;
            start_async_scan();
        }
        if (preview_if_unattached) {
            publish_preview(screen_w, screen_h, now_ms);
        }
        return;
    }

    if (now_ms - last_struct_ms_ >= 500) {
        last_struct_ms_ = now_ms;
        refresh_steam_audio_cam();
        if (!reader_.refresh_structure(cached_world_, cached_local_pawn_)) {
            reset_match_state();
            return;
        }
    }

    float vp[16]{};
    esp::Vec3 cam_pos{};
    if (!read_view_matrix(vp, cam_pos)) {
        // Camera object changed or was torn down (e.g. lobby -> match camera swap,
        // or spectator camera switch). Drop only the camera pointer so SteamAudioManager
        // or the camera scan can re-acquire it without throwing away a valid cached_world_
        // (which has its own refresh_structure + frozen-tick liveness check below).
        cached_camera_native_ = 0;
        scanned_camera_.store(0, std::memory_order_relaxed);
        return;
    }
    if (now_ms - last_values_ms_ >= 100) {
        last_values_ms_ = now_ms;
        reader_.refresh_values();

        // Liveness check: a live match's actor-snapshot ring always advances its tick.
        // Map/round change frees the old ClientWorld, but on IL2CPP's non-compacting
        // heap that memory is often left byte-identical for a while, so every read
        // above keeps "succeeding" on stale data forever -- cached_world_ never gets
        // reset by a hard failure because there isn't one. Catch it by frozen tick
        // instead and force a full rescan (world + camera + local pawn + aim
        // transforms) for the new instance.
        if (reader_.players().empty()) {
            if (empty_world_since_ms_ == 0) {
                empty_world_since_ms_ = now_ms;
            } else if (now_ms - empty_world_since_ms_ >= 4000) {
                LOGW("World 0x%llx has 0 players for >=4000ms, full reset + rescan",
                     static_cast<unsigned long long>(cached_world_));
                reset_match_state();
                return;
            }
        } else {
            empty_world_since_ms_ = 0;
        }

        if (reader_.has_tick()) {
            if (!world_tick_tracking_ || reader_.last_tick() != last_seen_world_tick_) {
                last_seen_world_tick_ = reader_.last_tick();
                world_tick_changed_ms_ = now_ms;
                world_tick_tracking_ = true;
            } else if (now_ms - world_tick_changed_ms_ >= kWorldStaleMs) {
                LOGW("World tick frozen at %u for >=%llums, world=0x%llx is stale, full reset + rescan",
                     last_seen_world_tick_, static_cast<unsigned long long>(kWorldStaleMs),
                     static_cast<unsigned long long>(cached_world_));
                reset_match_state();
                return;
            }
        } else {
            // No snapshot ring right now (lobby / match still loading) -- not evidence of
            // staleness by itself, just stop tracking until a real tick shows up again.
            world_tick_tracking_ = false;
        }
    }

    esp::WorldToScreenFn w2s = [&](const esp::Vec3& world_pt, esp::Vec3& out) {
        project_vp_matrix(vp, screen_w, screen_h, world_pt, out);
    };

    auto snap = std::make_shared<esp::WorldSnapshot>();
    snap->timestamp_ms = now_ms;
    snap->screen = {screen_w, screen_h};
    snap->local_pos = cam_pos;
    snap->local_pose_valid = true;

    // Identify local player by the reader's own is_local flag (player_reader derives
    // this from the local apr's net object id, not from camera distance).
    uint8_t local_id = 0;
    uint8_t local_team = 0;
    uintptr_t local_pawn = 0;
    uintptr_t local_boe = 0;
    for (const auto& tp : reader_.players()) {
        if (!tp.is_local) continue;
        local_id = tp.id;
        local_pawn = tp.pawn;
        local_boe = tp.boe;
        if (tp.has_actor) local_team = tp.team;
        if (tp.has_hp && tp.hp == 0) {
            local_id = 0;
            local_pawn = 0;
            local_boe = 0;
            local_team = 0;
        } else {
            esp::Vec3 ref = read_transform_position(tp.head_tf);
            if (ref.x == 0.f && ref.y == 0.f && ref.z == 0.f) {
                ref = read_transform_position(tp.feet_tf);
                if (ref.x != 0.f || ref.y != 0.f || ref.z != 0.f) ref.y += 1.5f;
            }
            if (ref.x != 0.f || ref.y != 0.f || ref.z != 0.f) {
                const float dx = ref.x - cam_pos.x;
                const float dy = ref.y - cam_pos.y;
                const float dz = ref.z - cam_pos.z;
                if (dx * dx + dy * dy + dz * dz > 6.25f) {  // > 2.5m: stale/spectating pawn
                    local_id = 0;
                    local_pawn = 0;
                    local_boe = 0;
                    local_team = 0;
                }
            }
        }
        break;
    }
    const bool cam_is_default_menu = (std::fabs(cam_pos.x) < 0.01f &&
                                      std::fabs(cam_pos.y) < 0.01f &&
                                      std::fabs(cam_pos.z + 10.0f) < 0.01f);
    if (local_id == 0 && !cam_is_default_menu) {
        float best_d2 = 1.0f;  // 1.0m radius around camera
        for (const auto& tp : reader_.players()) {
            if (tp.has_hp && tp.hp == 0) continue;
            esp::Vec3 ref = read_transform_position(tp.head_tf);
            if (ref.x == 0.f && ref.y == 0.f && ref.z == 0.f) {
                ref = read_transform_position(tp.feet_tf);
                if (ref.x == 0.f && ref.y == 0.f && ref.z == 0.f) continue;
                ref.y += 1.5f;
            }
            const float dx = ref.x - cam_pos.x;
            const float dy = ref.y - cam_pos.y;
            const float dz = ref.z - cam_pos.z;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < best_d2) {
                best_d2 = d2;
                local_id = tp.id;
                local_pawn = tp.pawn;
                local_boe = tp.boe;
                local_team = tp.has_actor ? tp.team : 0;
            }
        }
    }
    if (local_pawn == 0 && cached_local_pawn_ != 0) {
        restore_third_person();
        tp_driver_ = 0;
        tp_offset_saved_ = false;
        cached_local_pawn_ = 0;
        local_boe_ = 0;
        aim_pitch_tf_ = 0;
        aim_yaw_tf_ = 0;
        prev_aim_valid_ = false;
    }
    if (local_boe != 0) {
        local_boe_ = local_boe;
    }
    if (local_pawn != 0 && local_pawn != cached_local_pawn_) {
        restore_third_person();
        tp_driver_ = 0;
        tp_offset_saved_ = false;
        cached_local_pawn_ = local_pawn;
        find_local_aim_transforms(local_pawn);
    }
    apply_third_person(local_pawn);

    const esp::Vec3 local_pos = cam_pos;
    const float cx = screen_w * 0.5f;
    const float cy = screen_h * 0.5f;
    float best_fov_sq = aim_cfg_.fov_px * aim_cfg_.fov_px;
    AimTarget best_target{};
    bool trigger_hit = false;
    const float trig_r_sq = trigger_cfg_.fov_px * trigger_cfg_.fov_px;

    for (const auto& tp : reader_.players()) {
        if (local_id != 0 && tp.id == local_id) continue;
        if (tp.has_hp && tp.hp == 0) continue;

        esp::Vec3 feet = read_transform_position(tp.feet_tf);
        esp::Vec3 head = read_transform_position(tp.head_tf);
        const bool head_valid = (head.x != 0.f || head.y != 0.f || head.z != 0.f);
        if (!head_valid) {
            head = {feet.x, feet.y + 1.7f, feet.z};
        }

        esp::PlayerEsp pe;
        pe.id = tp.id;
        pe.teammate = (local_team != 0) && tp.has_actor && (tp.team == local_team);
        pe.feet = feet;
        pe.head = head;
        pe.has_vitals = tp.has_hp;
        pe.hp = tp.has_hp ? static_cast<int>(tp.hp) : -1;
        pe.armor = tp.has_hp ? static_cast<int>(tp.armor) : -1;
        pe.helmet = tp.helmet;
        pe.has_weapon = tp.has_weapon;
        pe.ammo = tp.has_weapon ? static_cast<int>(tp.clip) : -1;
        pe.ammo_max = tp.has_weapon ? static_cast<int>(tp.reserve) : -1;
        pe.scoped = tp.scoped;
        pe.reloading = tp.reloading;
        pe.has_bomb = tp.has_bomb;
        pe.name = tp.name;
        pe.money = tp.has_actor ? static_cast<int>(tp.money) : -1;
        pe.ping_ms = tp.has_ping ? static_cast<int>(tp.ping) : -1;

        const float dx = feet.x - local_pos.x;
        const float dy = feet.y - local_pos.y;
        const float dz = feet.z - local_pos.z;
        pe.distance_m = std::sqrt(dx * dx + dy * dy + dz * dz);

        if (esp::build_player_screen_record(w2s, feet, head_valid ? &head : nullptr, true, screen_w, screen_h, 1.0f, pe.screen)) {
            if (vis_fn_ && pe.screen.rect_visible && pe.distance_m <= aim_cfg_.max_distance_m) {
                pe.visible = vis_fn_(cam_pos, head);
            } else {
                pe.visible = true;
            }
            if (skeleton_enabled_ && pe.screen.rect_visible) {
                build_skeleton_pose(w2s, screen_h, feet, head, local_pos, pe.preview_pose);
            }

            if (trigger_cfg_.enabled && !trigger_hit && pe.screen.rect_visible &&
                (!pe.teammate || trigger_cfg_.allies) &&
                (!trigger_cfg_.visible_check || pe.visible)) {
                const float nx = std::clamp(cx, pe.screen.rect_left, pe.screen.rect_right);
                const float ny = std::clamp(cy, pe.screen.rect_top, pe.screen.rect_bottom);
                const float tdx = cx - nx;
                const float tdy = cy - ny;
                if (tdx * tdx + tdy * tdy <= trig_r_sq) {
                    trigger_hit = true;
                }
            }

            if (aim_cfg_.enabled && (!pe.teammate || aim_cfg_.allies) &&
                (!aim_cfg_.visible_check || pe.visible) &&
                pe.distance_m <= aim_cfg_.max_distance_m) {
                const esp::Vec3 aim_pt = (aim_cfg_.bone == 0)
                    ? head
                    : esp::Vec3{feet.x + (head.x - feet.x) * 0.72f,
                                feet.y + (head.y - feet.y) * 0.72f,
                                feet.z + (head.z - feet.z) * 0.72f};
                esp::Vec3 sp{};
                w2s(aim_pt, sp);
                if (std::isfinite(sp.x) && std::isfinite(sp.y) && sp.z > 0.01f) {
                    const float sx = sp.x;
                    const float sy = screen_h - sp.y;
                    const float ddx = sx - cx;
                    const float ddy = sy - cy;
                    const float fov_sq = ddx * ddx + ddy * ddy;
                    if (fov_sq <= best_fov_sq) {
                        best_fov_sq = fov_sq;
                        best_target.valid = true;
                        best_target.player_id = pe.id;
                        best_target.screen = {sx, sy};
                        best_target.world = aim_pt;
                    }
                }
            }

            snap->players.push_back(std::move(pe));
        }
    }

    aim_target_ = best_target;
    if (aim_cfg_.enabled && aim_target_.valid) {
        apply_aimbot(cam_pos, aim_target_.world, now_ms);
    } else {
        prev_aim_valid_ = false;
    }
    update_triggerbot(trigger_hit, now_ms);

    static uint64_t last_diag_ms = 0;
    if (now_ms - last_diag_ms >= 2000) {
        last_diag_ms = now_ms;
        if (!snap->players.empty()) {
            const auto& p0 = snap->players[0];
            LOGI("Tick: screen=%.0fx%.0f players=%zu snap=%zu local_id=%u team=%u cam=(%.1f,%.1f,%.1f) aim_valid=%d | p0: feet=(%.1f,%.1f,%.1f) dist=%.1f vis=%d rect=(%.0f,%.0f,%.0f,%.0f)",
                 screen_w, screen_h, reader_.players().size(), snap->players.size(),
                 static_cast<unsigned>(local_id), static_cast<unsigned>(local_team),
                 cam_pos.x, cam_pos.y, cam_pos.z, aim_target_.valid ? 1 : 0,
                 p0.feet.x, p0.feet.y, p0.feet.z, p0.distance_m,
                 p0.screen.rect_visible ? 1 : 0,
                 p0.screen.rect_left, p0.screen.rect_top, p0.screen.rect_right, p0.screen.rect_bottom);
        } else {
            LOGI("Tick: screen=%.0fx%.0f players=%zu snap=0 local_id=%u team=%u cam=(%.1f,%.1f,%.1f) aim_valid=%d",
                 screen_w, screen_h, reader_.players().size(),
                 static_cast<unsigned>(local_id), static_cast<unsigned>(local_team),
                 cam_pos.x, cam_pos.y, cam_pos.z, aim_target_.valid ? 1 : 0);
        }
    }

    snapshots_.publish(std::move(snap));
}

uintptr_t ExtGame::resolve_transform_rot_addr(uintptr_t managed_transform) const {
    uintptr_t hierarchy = 0;
    int32_t index = -1;
    if (!resolve_transform_access(managed_transform, hierarchy, index)) return 0;

    uintptr_t local_transforms = 0;
    if (!mem_.read(hierarchy + 0x18, local_transforms) || !local_transforms) return 0;
    return local_transforms + static_cast<uintptr_t>(index) * 0x30 + 0x10;
}

uintptr_t ExtGame::find_component(uintptr_t object, const char* class_name) const {
    if (!object) return 0;
    uintptr_t container = 0;
    if (!mem_.read(object + 0x20, container) || !container) return 0;

    for (uint32_t off = 0x10; off <= 0x38; off += 8) {
        uintptr_t arr = 0;
        uint64_t alen = 0;
        if (!mem_.read(container + off, arr) || !arr) continue;
        if (!mem_.read(arr + 0x18, alen) || alen == 0 || alen > 256) continue;
        for (uint64_t i = 0; i < alen; ++i) {
            uintptr_t comp = 0;
            std::string cname;
            if (!mem_.read(arr + 0x20 + i * 8, comp) || !comp) continue;
            if (net_.class_name(comp, cname) && cname == class_name) return comp;
        }
    }
    return 0;
}

void ExtGame::find_local_aim_transforms(uintptr_t local_pawn) {
    aim_pitch_tf_ = 0;
    aim_yaw_tf_ = 0;
    if (!local_pawn) return;

    const uintptr_t rxj = find_component(local_pawn, "rxj");
    if (!rxj) return;

    uintptr_t cam_tf = 0, body_tf = 0;
    mem_.read(rxj + 0x48, cam_tf);
    mem_.read(rxj + 0x50, body_tf);
    aim_pitch_tf_ = cam_tf;
    aim_yaw_tf_ = body_tf;
    if (aim_pitch_tf_ && aim_yaw_tf_) {
        LOGI("Found local aim rxj=0x%llx (pitch_tf=0x%llx, yaw_tf=0x%llx)",
             static_cast<unsigned long long>(rxj),
             static_cast<unsigned long long>(aim_pitch_tf_),
             static_cast<unsigned long long>(aim_yaw_tf_));
    }
}

void ExtGame::apply_aimbot(const esp::Vec3& local_eye, const esp::Vec3& target_world, uint64_t now_ms) {
    if (!aim_pitch_tf_ || !aim_yaw_tf_) return;
    if (now_ms < aim_pause_until_ms_) {
        prev_aim_valid_ = false;
        return;
    }

    const uintptr_t pitch_addr = resolve_transform_rot_addr(aim_pitch_tf_);
    const uintptr_t yaw_addr = resolve_transform_rot_addr(aim_yaw_tf_);
    if (!pitch_addr || !yaw_addr) return;

    float q_pitch[4]{}, q_yaw[4]{};
    if (!mem_.read_bytes(pitch_addr, q_pitch, sizeof(q_pitch)) ||
        !mem_.read_bytes(yaw_addr, q_yaw, sizeof(q_yaw))) {
        return;
    }

    const float dx = target_world.x - local_eye.x;
    const float dy = target_world.y - local_eye.y;
    const float dz = target_world.z - local_eye.z;
    const float horiz = std::sqrt(dx * dx + dz * dz);
    if (horiz < 1e-4f) return;

    constexpr float kRadToDeg = 57.2957795f;
    constexpr float kDegToRad = 0.0174532925f;

    const float cur_pitch = normalize_deg(2.0f * std::atan2(q_pitch[0], q_pitch[3]) * kRadToDeg);
    const float cur_yaw = normalize_deg(2.0f * std::atan2(q_yaw[1], q_yaw[3]) * kRadToDeg);

    const float desired_pitch = std::clamp(-std::atan2(dy, horiz) * kRadToDeg, -89.0f, 89.0f);
    const float desired_yaw = std::atan2(dx, dz) * kRadToDeg;
    const float err_pitch = desired_pitch - cur_pitch;
    const float err_yaw = normalize_deg(desired_yaw - cur_yaw);

    // hold_norm in [0,1]: how hard the lock resists manual stick/touch movement trying
    // to pull it off target, independent of travel speed (aim_cfg_.smooth). At hold=0
    // this reduces to the old fixed break thresholds (1.2 / 0.35 / -0.15); at hold=1
    // the break thresholds are ~4x harder to hit, so only a deliberate hard flick breaks
    // the lock, and the post-break pause is cut so it re-grabs almost immediately.
    const float hold_norm = std::clamp(aim_cfg_.hold, 0.0f, 1.0f);
    const float break_scale = 1.0f + hold_norm * 3.0f;
    const float mag_thresh = 1.2f * break_scale;
    const float mag_dot_thresh = 0.35f * break_scale;
    const float dot_thresh = -0.15f;
    const uint64_t pause_ms = static_cast<uint64_t>(220.0f * (1.0f - 0.7f * hold_norm));

    if (prev_aim_valid_) {
        const float manual_dpitch = cur_pitch - prev_aim_pitch_;
        const float manual_dyaw = normalize_deg(cur_yaw - prev_aim_yaw_);
        const float manual_mag = std::sqrt(manual_dpitch * manual_dpitch + manual_dyaw * manual_dyaw);
        const float dot = manual_dyaw * err_yaw + manual_dpitch * err_pitch;
        if (manual_mag > mag_thresh || (manual_mag > mag_dot_thresh && dot < dot_thresh)) {
            aim_pause_until_ms_ = now_ms + pause_ms;
            prev_aim_valid_ = false;
            return;
        }
    }

    const float smooth = std::max(1.0f, aim_cfg_.smooth);
    const float new_pitch = std::clamp(cur_pitch + err_pitch / smooth, -89.0f, 89.0f);
    const float new_yaw = normalize_deg(cur_yaw + err_yaw / smooth);

    const float hp = new_pitch * 0.5f * kDegToRad;
    const float hy = new_yaw * 0.5f * kDegToRad;
    const float out_q_pitch[4] = {std::sin(hp), 0.0f, 0.0f, std::cos(hp)};
    const float out_q_yaw[4]   = {0.0f, std::sin(hy), 0.0f, std::cos(hy)};

    mem_.write_bytes(pitch_addr, out_q_pitch, sizeof(out_q_pitch));
    mem_.write_bytes(yaw_addr, out_q_yaw, sizeof(out_q_yaw));
    prev_aim_pitch_ = new_pitch;
    prev_aim_yaw_ = new_yaw;
    prev_aim_valid_ = true;
}

void ExtGame::update_triggerbot(bool target_in_fov, uint64_t now_ms) {
    if (!trigger_cfg_.enabled || local_boe_ == 0) {
        if (trigger_holding_ && local_boe_ != 0) {
            const uint8_t zero = 0;
            mem_.write_bytes(local_boe_ + PlayerReader::kBoeAttackOffset, &zero, sizeof(zero));
        }
        trigger_holding_ = false;
        trigger_fire_at_ms_ = 0;
        return;
    }

    if (trigger_holding_) {
        if (now_ms >= trigger_release_at_ms_) {
            const uint8_t zero = 0;
            mem_.write_bytes(local_boe_ + PlayerReader::kBoeAttackOffset, &zero, sizeof(zero));
            trigger_holding_ = false;
            trigger_fire_at_ms_ = 0;
        } else {
            const uint8_t one = 1;
            mem_.write_bytes(local_boe_ + PlayerReader::kBoeAttackOffset, &one, sizeof(one));
        }
        return;
    }

    if (!target_in_fov) {
        trigger_fire_at_ms_ = 0;
        return;
    }

    if (trigger_fire_at_ms_ == 0) {
        const float lo = std::max(0.0f, std::min(trigger_cfg_.min_delay_ms, trigger_cfg_.max_delay_ms));
        const float hi = std::max(lo, trigger_cfg_.max_delay_ms);
        const uint64_t span = static_cast<uint64_t>(hi - lo);
        const uint64_t jitter = (span > 0) ? ((now_ms * 2654435761ull) % (span + 1)) : 0;
        trigger_fire_at_ms_ = now_ms + static_cast<uint64_t>(lo) + jitter;
    }

    if (now_ms >= trigger_fire_at_ms_) {
        const uint8_t one = 1;
        mem_.write_bytes(local_boe_ + PlayerReader::kBoeAttackOffset, &one, sizeof(one));
        trigger_holding_ = true;
        trigger_release_at_ms_ = now_ms + static_cast<uint64_t>(std::max(10.0f, trigger_cfg_.hold_ms));
    }
}

void ExtGame::restore_third_person() {
    if (!tp_active_ || tp_driver_ == 0 || !tp_offset_saved_) {
        tp_active_ = false;
        return;
    }
    std::string cls;
    if (net_.class_name(tp_driver_, cls) && cls == "mij") {
        mem_.write_bytes(tp_driver_ + 0x38, tp_orig_offset_, sizeof(tp_orig_offset_));
    }
    tp_active_ = false;
}

void ExtGame::apply_third_person(uintptr_t local_pawn) {
    if (!tp_cfg_.enabled || local_pawn == 0) {
        restore_third_person();
        return;
    }

    if (tp_driver_ == 0) {
        struct CompOff { const char* name; uint32_t off; };
        static constexpr CompOff kCandidates[] = {
            {"afc", 0x50},
            {"cwk", 0x50},
            {"jfw", 0x38},
            {"tvq", 0x30},
        };
        for (const auto& cand : kCandidates) {
            const uintptr_t comp = find_component(local_pawn, cand.name);
            if (!comp) continue;
            uintptr_t drv = 0;
            if (!mem_.read(comp + cand.off, drv) || drv < 0x10000) continue;
            std::string cls;
            if (!net_.class_name(drv, cls) || cls != "mij") continue;
            uintptr_t cam = 0;
            if (!mem_.read(drv + 0x20, cam) || cam < 0x10000) continue;
            float orig[3]{};
            if (!mem_.read_bytes(drv + 0x38, orig, sizeof(orig))) continue;
            if (!std::isfinite(orig[0]) || !std::isfinite(orig[1]) || !std::isfinite(orig[2])) continue;
            const float mag2 = orig[0] * orig[0] + orig[1] * orig[1] + orig[2] * orig[2];
            if (mag2 > 4.0f) continue;

            tp_driver_ = drv;
            tp_orig_offset_[0] = orig[0];
            tp_orig_offset_[1] = orig[1];
            tp_orig_offset_[2] = orig[2];
            tp_offset_saved_ = true;
            LOGI("Found TP driver %s+0x%x -> mij=0x%llx (orig=%.2f,%.2f,%.2f)",
                 cand.name, cand.off, static_cast<unsigned long long>(drv),
                 orig[0], orig[1], orig[2]);
            break;
        }
        if (tp_driver_ == 0) return;
    }

    std::string cls;
    if (!net_.class_name(tp_driver_, cls) || cls != "mij") {
        tp_driver_ = 0;
        tp_offset_saved_ = false;
        tp_active_ = false;
        return;
    }

    const float offset[3] = {
        std::clamp(tp_cfg_.shoulder, -1.0f, 1.0f),
        std::clamp(tp_cfg_.height, -0.2f, 1.5f),
        -std::clamp(tp_cfg_.distance, 1.0f, 5.0f),
    };
    if (mem_.write_bytes(tp_driver_ + 0x38, offset, sizeof(offset))) {
        tp_active_ = true;
    }
}

void ExtGame::publish_preview(float screen_w, float screen_h, uint64_t now_ms) {
    auto snap = std::make_shared<esp::WorldSnapshot>();
    snap->timestamp_ms = now_ms;
    snap->screen = {screen_w, screen_h};

    esp::PlayerEsp demo;
    demo.id = 1;
    demo.teammate = false;
    demo.visible = true;
    demo.alive = true;
    demo.has_vitals = true;
    demo.hp = 85;
    demo.armor = 100;
    demo.helmet = true;
    demo.name = "Preview";
    demo.distance_m = 18.0f;
    demo.screen.rect_left = screen_w * 0.46f;
    demo.screen.rect_right = screen_w * 0.54f;
    demo.screen.rect_top = screen_h * 0.35f;
    demo.screen.rect_bottom = screen_h * 0.65f;
    demo.screen.height_px = demo.screen.rect_bottom - demo.screen.rect_top;
    demo.screen.rect_visible = true;
    demo.screen.feet_ok = true;
    demo.screen.head_ok = true;

    const float cx = screen_w * 0.50f;
    const float top = demo.screen.rect_top;
    const float h = demo.screen.height_px;
    const esp::Vec2 head{cx, top + h * 0.08f};
    const esp::Vec2 neck{cx, top + h * 0.16f};
    const esp::Vec2 chest{cx, top + h * 0.25f};
    const esp::Vec2 pelvis{cx, top + h * 0.50f};
    const esp::Vec2 l_sh{cx - h * 0.13f, top + h * 0.25f};
    const esp::Vec2 r_sh{cx + h * 0.13f, top + h * 0.25f};
    const esp::Vec2 l_hand{cx - h * 0.16f, top + h * 0.52f};
    const esp::Vec2 r_hand{cx + h * 0.16f, top + h * 0.52f};
    const esp::Vec2 l_foot{cx - h * 0.09f, demo.screen.rect_bottom};
    const esp::Vec2 r_foot{cx + h * 0.09f, demo.screen.rect_bottom};
    demo.preview_pose = {
        {head, neck, true}, {neck, chest, false}, {chest, pelvis, false},
        {chest, l_sh, false}, {l_sh, l_hand, false},
        {chest, r_sh, false}, {r_sh, r_hand, false},
        {pelvis, l_foot, false}, {pelvis, r_foot, false}
    };

    if (aim_cfg_.enabled) {
        aim_target_.valid = true;
        aim_target_.player_id = demo.id;
        aim_target_.screen = (aim_cfg_.bone == 0) ? head : chest;
    } else {
        aim_target_.valid = false;
    }

    snap->players.push_back(std::move(demo));

    snapshots_.publish(std::move(snap));
}

void ExtGame::sync_visual_config(esp::VisualsConfig& cfg) {
    cfg.enabled = (cfg::esp::box || cfg::esp::box3d || cfg::esp::skeleton || cfg::esp::name ||
                   cfg::esp::health || cfg::esp::armor || cfg::esp::weapon || cfg::esp::tracers) ? 1 : 0;
    cfg.include_teammates = cfg::esp::teammates ? 1 : 0;
    cfg.box = (cfg::esp::box || cfg::esp::box3d) ? 1 : 0;
    cfg.box_style = cfg::esp::box3d ? 4 : (cfg::esp::box_type == 1 ? 1 : 0);
    cfg.box_rounding = cfg::esp::box_rounding;
    cfg.box_thickness = cfg::esp::line_width;
    cfg.skeleton = cfg::esp::skeleton ? 1 : 0;
    cfg.skeleton_thickness = cfg::esp::line_width;
    cfg.name = cfg::esp::name ? 1 : 0;
    cfg.health_bar = cfg::esp::health ? 1 : 0;
    cfg.armor_bar = cfg::esp::armor ? 1 : 0;
    cfg.weapon = cfg::esp::weapon ? 1 : 0;
    cfg.snaplines = cfg::esp::tracers ? 1 : 0;
    cfg.snapline_thickness = cfg::esp::line_width;
    cfg.distance = cfg::esp::distance ? 1 : 0;
    cfg.distance_fade_end = cfg::esp::range;

    auto to_col = [](const ImVec4& v) -> esp::ColorCfg {
        return {v.x, v.y, v.z, v.w};
    };
    cfg.enemy_box_visible_color = to_col(cfg::esp::box_col);
    cfg.enemy_skeleton_visible_color = to_col(cfg::esp::skeleton_col);
    cfg.name_color = to_col(cfg::esp::name_col);
    cfg.full_health_color = to_col(cfg::esp::health_col);
    cfg.distance_color = to_col(cfg::esp::distance_col);
}

}  // namespace game

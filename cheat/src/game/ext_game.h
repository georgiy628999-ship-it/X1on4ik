
// ================================================================================
// Source code from @imguisource_bot
// Primary: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Secondary: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "../core/projection.h"
#include "../func/snapshot.h"
#include "../func/visuals_config.gen.h"
#include "../platform/ext_memory.h"
#include "net_world.h"
#include "player_reader.h"

namespace game {

/// Build-specific static RVAs inside libunity.so (from dump/script.json & libunity.so).
struct ExternalOffsets {
    uintptr_t yjf_typeinfo_rva = 0xD048D30;        // yjf_TypeInfo (ClientWorld)
    uintptr_t camera_typeinfo_rva = 0xD0310F8;     // UnityEngine.Camera_TypeInfo
    uintptr_t steam_audio_typeinfo_rva = 0xD03C980;// SteamAudio.SteamAudioManager_TypeInfo
    uintptr_t steam_audio_camera_offset = 0x108;   // SteamAudioManager.mMainCamera
    uintptr_t camera_view_offset = 0x70;           // native Camera + 0x70 -> worldToCameraMatrix
    uintptr_t camera_proj_offset = 0xB0;           // native Camera + 0xB0 -> projectionMatrix
    uintptr_t aim_view_state_offset = 0;           // optional: local_player + offset -> ViewState*
    uintptr_t aim_pitch_offset = 0;
    uintptr_t aim_yaw_offset = 0;
};

struct AimConfig {
    bool enabled = false;
    int bone = 0;              // 0 = Head, 1 = Chest
    float fov_px = 65.0f;
    float max_distance_m = 100.0f;
    float smooth = 4.0f;
    float hold = 0.5f;          // 0..1 - resistance to manual input trying to break the lock off target
    bool allies = false;
    bool visible_check = true;
};

struct AimTarget {
    bool valid = false;
    uint64_t player_id = 0;
    esp::Vec2 screen{};
    esp::Vec3 world{};
};

struct TpConfig {
    bool enabled = false;
    float distance = 3.0f;
    float height = 0.3f;
    float shoulder = 0.0f;
};

struct TriggerConfig {
    bool enabled = false;
    float fov_px = 18.0f;
    bool visible_check = true;
    bool allies = false;
    float min_delay_ms = 40.0f;
    float max_delay_ms = 110.0f;
    float hold_ms = 70.0f;
};

/// Coordinates memory attachment, player reading, and ESP snapshot generation.
class ExtGame {
public:
    using VisibilityFn = std::function<bool(const esp::Vec3&, const esp::Vec3&)>;

    ExtGame();
    ~ExtGame();

    void set_package(const char* pkg) { package_name_ = pkg ? pkg : "com.axlebolt.standoff2"; }
    void set_self_mode(bool enabled) { self_mode_ = enabled; }
    void set_offsets(const ExternalOffsets& off) { offsets_ = off; }
    void set_skeleton_enabled(bool enabled) { skeleton_enabled_ = enabled; }
    void set_aim_config(const AimConfig& cfg) { aim_cfg_ = cfg; }
    void set_tp_config(const TpConfig& cfg) { tp_cfg_ = cfg; }
    void set_trigger_config(const TriggerConfig& cfg) { trigger_cfg_ = cfg; }
    void set_visibility_fn(VisibilityFn fn) { vis_fn_ = std::move(fn); }

    /// Polls target process, refreshes PlayerReader, and publishes a new WorldSnapshot.
    void tick(float screen_w, float screen_h, uint64_t now_ms, bool preview_if_unattached = false);

    bool is_attached() const { return mem_.is_attached(); }
    pid_t pid() const { return mem_.pid(); }
    uintptr_t unity_base() const { return mem_.module_base(); }

    const esp::SnapshotBuffer& snapshots() const { return snapshots_; }
    const PlayerReader& reader() const { return reader_; }
    const AimTarget& aim_target() const { return aim_target_; }

    /// Synchronizes ui_new cfg::esp options into esp::VisualsConfig.
    static void sync_visual_config(esp::VisualsConfig& cfg);

private:
    void start_async_scan();
    void stop_async_scan();
    // Drops every cached pointer tied to one specific match/round instance
    // (world, camera, local pawn, aim pitch/yaw transforms) and forces a
    // full rescan. Called on detach, on a detected stale/frozen world, and
    // whenever the camera object itself goes bad -- see ext_game.cpp.
    void reset_match_state();
    bool read_view_matrix(float out_vp[16], esp::Vec3& out_cam_pos) const;
    bool resolve_transform_access(uintptr_t managed_transform, uintptr_t& out_hierarchy, int32_t& out_index) const;
    esp::Vec3 read_transform_position(uintptr_t managed_transform) const;
    uintptr_t resolve_transform_rot_addr(uintptr_t managed_transform) const;
    // Generic IL2CPP component lookup: object+0x20 -> component container, container
    // holds up to 6 component-array pointers at +0x10..+0x38, each array is
    // [count @+0x18][entries @+0x20]. Matches by exact IL2CPP class name via
    // net_.class_name(). Used for the aim pitch/yaw rig ("rxj").
    uintptr_t find_component(uintptr_t object, const char* class_name) const;
    void find_local_aim_transforms(uintptr_t local_pawn);
    void apply_aimbot(const esp::Vec3& local_eye, const esp::Vec3& target_world, uint64_t now_ms);
    void apply_third_person(uintptr_t local_pawn);
    void restore_third_person();
    void update_triggerbot(bool target_in_fov, uint64_t now_ms);
    void publish_preview(float screen_w, float screen_h, uint64_t now_ms);

    const char* package_name_ = "com.axlebolt.standoff2";
    bool self_mode_ = false;
    ExternalOffsets offsets_{};
    bool skeleton_enabled_ = false;
    AimConfig aim_cfg_{};
    AimTarget aim_target_{};
    TpConfig tp_cfg_{};
    TriggerConfig trigger_cfg_{};
    VisibilityFn vis_fn_{};
    platform::ExtMemory mem_;
    net::NetReader net_;
    PlayerReader reader_;
    esp::SnapshotBuffer snapshots_;

    uintptr_t cached_world_ = 0;
    uintptr_t cached_camera_native_ = 0;
    uintptr_t cached_local_pawn_ = 0;
    uintptr_t local_boe_ = 0;
    uintptr_t aim_pitch_tf_ = 0;
    uintptr_t aim_yaw_tf_ = 0;
    uintptr_t tp_driver_ = 0;
    bool tp_offset_saved_ = false;
    float tp_orig_offset_[3]{};
    bool tp_active_ = false;
    bool prev_aim_valid_ = false;
    float prev_aim_yaw_ = 0.0f;
    float prev_aim_pitch_ = 0.0f;
    uint64_t aim_pause_until_ms_ = 0;
    bool trigger_holding_ = false;
    uint64_t trigger_fire_at_ms_ = 0;
    uint64_t trigger_release_at_ms_ = 0;

    std::atomic<bool> scan_running_{false};
    std::atomic<bool> scan_cancel_{false};
    std::atomic<uintptr_t> scanned_world_{0};
    std::atomic<uintptr_t> scanned_camera_{0};
    std::thread scan_thread_;
    uint64_t last_attach_try_ms_ = 0;
    uint64_t last_scan_try_ms_ = 0;
    uint64_t last_struct_ms_ = 0;
    uint64_t last_values_ms_ = 0;

    // Liveness tracking for cached_world_: a live match's actor-snapshot ring (wst_tick)
    // always advances. A map/round change frees the old ClientWorld, but IL2CPP's
    // non-compacting heap usually leaves that memory byte-identical for a while, so
    // every structural read keeps "succeeding" on stale data forever unless we check
    // for forward progress ourselves. See PlayerReader::last_tick()/has_tick().
    uint32_t last_seen_world_tick_ = 0;
    uint64_t world_tick_changed_ms_ = 0;
    uint64_t empty_world_since_ms_ = 0;
    bool world_tick_tracking_ = false;
    static constexpr uint64_t kWorldStaleMs = 3000;
};

}  // namespace game

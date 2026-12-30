
// ================================================================================
// [METADATA]
// BOT=https://t.me/imguisource_bot
// MAIN_CHANNEL=https://t.me/ImGui_Source_FIXNEY
// EXTRA_CHANNEL=https://t.me/il2cpp_src
// ================================================================================

#pragma once
#include "imgui.h"

namespace cfg {

namespace esp {
    inline bool box = true;
    inline bool box3d = false;
    inline bool skeleton = false;
    inline bool name = true;
    inline bool health = true;
    inline bool armor = false;
    inline bool weapon = true;
    inline bool distance = false;
    inline bool tracers = false;
    inline bool teammates = false;
    inline bool preview = false;

    inline int box_type = 0;
    inline float box_rounding = 0.f;
    inline float line_width = 1.5f;
    inline float range = 100.f;

    inline ImVec4 box_col = ImVec4(162/255.f, 144/255.f, 225/255.f, 1.f);
    inline ImVec4 skeleton_col = ImVec4(1.f, 1.f, 1.f, 1.f);
    inline ImVec4 name_col = ImVec4(1.f, 1.f, 1.f, 1.f);
    inline ImVec4 health_col = ImVec4(162/255.f, 144/255.f, 225/255.f, 1.f);
    inline ImVec4 distance_col = ImVec4(162/255.f, 144/255.f, 225/255.f, 1.f);
}

namespace aim {
    inline bool enabled = false;
    inline bool visible_check = true;
    inline bool fov_circle = false;
    inline bool crosshair = false;
    inline int bone = 0;         // 0 = Head, 1 = Chest
    inline float fov_radius = 120.f;
    inline float speed = 35.f;   // 5..100% (100% = instant) - travel speed toward the lock point
    inline float hold = 50.f;    // 0..100% - how hard it resists manual stick/touch input trying to pull the lock off target, independent of bone/speed
    inline ImVec4 fov_col = ImVec4(162/255.f, 144/255.f, 225/255.f, 0.85f);
}

// Native third-person: writes the local camera rig offset in the game's own
// ViewDriver (see game::ExtGame::apply_third_person / TpConfig). Not a redraw --
// the real client camera moves, so it survives occlusion/any overlay-blind anticheat
// check that only looks at the actual render camera.
namespace tp {
    inline bool enabled = false;
    inline float distance = 3.0f;  // meters behind pawn, clamped [1,5] in ExtGame
    inline float height = 0.3f;    // meters up, clamped [-0.2,1.5]
    inline float shoulder = 0.0f;  // meters left(-)/right(+), clamped [-1,1]
}

namespace trigger {
    inline bool enabled = false;
    inline float fov_radius = 18.f;     // crosshair radius, px
    inline bool visible_check = true;
    inline bool allies = false;
    inline float min_delay_ms = 40.f;
    inline float max_delay_ms = 110.f;
    inline float hold_ms = 70.f;
}

namespace misc {
    inline bool watermark = true;
    inline int target_fps = 60;
    inline bool quit_requested = false;
}

}  // namespace cfg

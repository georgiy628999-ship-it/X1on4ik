
// ================================================================================
// Bot: @imguisource_bot
// Channel #1: @ImGui_Source_FIXNEY | ImGui Source
// Channel #2: @il2cpp_src | shit src 🧨
// ================================================================================

#pragma once

#include "../core/projection.h"

namespace internal_il2cpp {

/// Initializes IL2CPP/Unity icall pointers (safe to call from render thread).
bool init();

/// Attaches the calling native thread to the IL2CPP domain once.
void ensure_thread_attached();

/// Returns true if there is no solid wall/obstacle between `from` and `to`.
bool is_line_clear(const esp::Vec3& from, const esp::Vec3& to);

/// Reads primary touch/mouse state from UnityEngine.Input if available.
bool poll_unity_touch(float screen_h, bool& out_down, float& out_x, float& out_y);

}  // namespace internal_il2cpp

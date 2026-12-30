
// ================================================================================
// ##################################################
// # Bot: t.me/imguisource_bot
// # Main: t.me/ImGui_Source_FIXNEY (ImGui Source)
// # Two: t.me/il2cpp_src (shit src 🧨)
// ##################################################
// ================================================================================

#pragma once

#include <cstdint>

namespace internal_hook {

/// Replaces a PLT/GOT entry for `symbol_name` inside the loaded ELF matching `module_substr`.
bool hook_plt(const char* module_substr, const char* symbol_name, void* replacement, void** original_out);

}  // namespace internal_hook

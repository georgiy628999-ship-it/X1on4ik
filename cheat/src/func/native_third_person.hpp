
// ================================================================================
// Сурс взят из бота @imguisource_bot
// Подпишись на ImGui Source: t.me/ImGui_Source_FIXNEY
// Подпишись на shit src 🧨: t.me/il2cpp_src
// ================================================================================

#pragma once
#include <cstdint>
namespace native_third_person {
void tick(bool enabled,float distance,float height,float shoulder,uint64_t local);
void pause();bool active();uint64_t camera();const char* status();
}


// ================================================================================
// Get latest sources from @imguisource_bot
// Join ImGui Source: t.me/ImGui_Source_FIXNEY
// Join shit src 🧨: t.me/il2cpp_src
// ================================================================================

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace platform::obf {

template <size_t N, uint32_t Seed>
class EncryptedString {
public:
    constexpr EncryptedString(const char (&str)[N]) : data_{} {
        for (size_t i = 0; i < N; ++i) {
            data_[i] = static_cast<uint8_t>(str[i]) ^ key_byte(i);
        }
    }

    ~EncryptedString() {
        volatile uint8_t* p = plain_;
        for (size_t i = 0; i < N; ++i) {
            p[i] = 0;
        }
    }

    const char* get() const {
        for (size_t i = 0; i < N; ++i) {
            plain_[i] = static_cast<uint8_t>(data_[i] ^ key_byte(i));
        }
        plain_[N - 1] = '\0';
        return reinterpret_cast<const char*>(plain_);
    }

private:
    static constexpr uint8_t key_byte(size_t idx) {
        uint32_t x = Seed ^ static_cast<uint32_t>(idx * 0x9E3779B9u + 0x7F4A7C15u);
        x ^= x >> 16;
        x *= 0x85EBCA6Bu;
        x ^= x >> 13;
        return static_cast<uint8_t>((x & 0xFFu) ^ 0x5Au);
    }

    uint8_t data_[N];
    mutable uint8_t plain_[N]{};
};

inline bool opaque_true() {
    volatile uint32_t a = 0x13572468u;
    volatile uint32_t b = 0x24681357u;
    return ((a ^ b) & 0xFFu) == 0x3Fu;
}

}  // namespace platform::obf

#define OBF_SEED_VAL (static_cast<uint32_t>((__LINE__ * 2654435761u) ^ (__COUNTER__ * 2246822519u)))
#define OBF(lit) (::platform::obf::EncryptedString<sizeof(lit), OBF_SEED_VAL>(lit).get())

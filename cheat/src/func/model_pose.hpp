
// ================================================================================
// Telegram:
// - Bot: https://t.me/imguisource_bot
// - ImGui Source: https://t.me/ImGui_Source_FIXNEY
// - shit src 🧨: https://t.me/il2cpp_src
// ================================================================================

#pragma once

#include "player.hpp"
#include <array>
#include <limits>

namespace model_pose {
inline constexpr std::array<int, 23> bone_ids = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 54, 23
};
struct pose {
    std::array<Vector3, bone_ids.size()> points{};
    std::array<bool, bone_ids.size()> present{};
    Vector3 position{};
    uint64_t bindings{};
};
struct screen_box { float left{}, top{}, right{}, bottom{}; };

// Called on the render thread; the checkpoint explains a rejected live sample.
inline const char* failure_stage = "none";
inline int failure_bone = -1;

template<size_t Size>
inline bool remote_literal(uint64_t address, const char (&expected)[Size]) {
    if (!plausible(address)) return false;
    char actual[Size]{};
    return mem_read(address, actual, Size) && std::memcmp(actual, expected, Size) == 0;
}

template<size_t NameSize, size_t NamespaceSize>
inline bool object_type(uint64_t object, uint64_t typeinfo,
                        const char (&name)[NameSize], const char (&space)[NamespaceSize]) {
    if (!plausible(object) || (object & 7)) return false;
    const uint64_t actual = rpm<uint64_t>(object);
    if (!plausible(actual) || (actual & 7)) return false;
    // An odd metadata-usage token is not an Il2CppClass*. Serialized objects may
    // exist before the game executes a method that resolves this particular slot.
    if (plausible(typeinfo) && !(typeinfo & 7)) return actual == typeinfo;
    uint64_t name_pointer{}, namespace_pointer{};
    return mem_read(actual + v100::class_name, &name_pointer, sizeof(name_pointer)) &&
        mem_read(actual + v100::class_namespace, &namespace_pointer, sizeof(namespace_pointer)) &&
        remote_literal(name_pointer, name) && remote_literal(namespace_pointer, space);
}


inline bool read_bones(uint64_t dictionary, std::array<uint64_t, bone_ids.size()>& transforms) {
    failure_stage = "bones dictionary header";
    // BonesDictionary -> SerializableDictionaryBase.m_dict -> Dictionary<enum, Transform>.
    const uint64_t runtime = rpm<uint64_t>(dictionary + 0x10);
    struct header { uint64_t entries; int count, free_list, free_count, version; };
    struct entry { int hash, next, key, padding; uint64_t value; };
    static_assert(sizeof(header) == 24 && sizeof(entry) == 24);
    header first{}, last{};
    if (!plausible(runtime) || !mem_read(runtime + 0x18, &first, sizeof(first)) ||
        !plausible(first.entries) || first.count <= 0 || first.count > 128 ||
        first.free_count < 0 || first.free_count > first.count) return false;
    failure_stage = "bones entry array length";
    const uint64_t length = rpm<uint64_t>(first.entries + v100::array_length);
    if (length < uint64_t(first.count) || length > 256) return false;
    failure_stage = "bones dictionary changed / unreadable";
    entry entries[128]{}, verification[128]{};
    const size_t bytes = size_t(first.count) * sizeof(entry);
    if (!mem_read(first.entries + v100::array_data, entries, bytes) ||
        !mem_read(first.entries + v100::array_data, verification, bytes) ||
        std::memcmp(entries, verification, bytes) != 0 ||
        !mem_read(runtime + 0x18, &last, sizeof(last)) ||
        std::memcmp(&first, &last, sizeof(first)) != 0 ||
        rpm<uint64_t>(dictionary + 0x10) != runtime) return false;
    const uint64_t transform_class = rpm<uint64_t>(proc::lib + v100::transform_typeinfo);
    failure_stage = "bone Transform type / duplicate key";
    std::array<bool, bone_ids.size()> seen{};
    for (int i = 0; i < first.count; ++i) {
        if (entries[i].hash < 0) continue;
        for (size_t bone = 0; bone < bone_ids.size(); ++bone) {
            if (entries[i].key != bone_ids[bone]) continue;
            failure_bone = bone_ids[bone];
            if (seen[bone]) return false;
            seen[bone] = true;
            // Optional humanoid joints (jaw, upper chest, toes) may be null.
            // Required joints are checked below, so no fixed-height fallback is used.
            if (!entries[i].value) continue;
            if (!object_type(entries[i].value, transform_class, "Transform", "UnityEngine")) return false;
            transforms[bone] = entries[i].value;
        }
    }
    failure_stage = "required hips / feet / head missing";
    failure_bone = -1;
    // Require hips, both feet and head; never invent standing height for a crouched model.
    return transforms[0] && transforms[5] && transforms[6] && transforms[10];
}

struct access { uint64_t hierarchy; int index; int padding; };
static_assert(sizeof(access) == 16 && sizeof(player::TransformEntry) == 48);
inline void diagnose(uint64_t object) {
    static long long last = 0;
    if (!diag::every(last, 5000)) return;
    const uint64_t model = player::find_part(object, rpm<uint64_t>(proc::lib + v100::model_typeinfo));
    const uint64_t bindings = model ? rpm<uint64_t>(model + 0x30) : 0;
    const uint64_t dictionary = bindings ? rpm<uint64_t>(bindings + 0x20) : 0;
    const uint64_t runtime = dictionary ? rpm<uint64_t>(dictionary + 0x10) : 0;
    diag::log("POSE", "unavailable stage=%s bone=%d player=0x%llx model=0x%llx bindings=0x%llx bones=0x%llx runtime=0x%llx count=%d; frame skipped",
        failure_stage, failure_bone, (unsigned long long)object, (unsigned long long)model, (unsigned long long)bindings,
        (unsigned long long)dictionary, (unsigned long long)runtime,
        runtime ? rpm<int>(runtime + 0x20) : -1);
    diag::log("POSE", "classes bindings=0x%llx slot=0x%llx bones=0x%llx slot=0x%llx transformSlot=0x%llx",
        (unsigned long long)rpm<uint64_t>(bindings),
        (unsigned long long)rpm<uint64_t>(proc::lib + v100::character_bindings_typeinfo),
        (unsigned long long)rpm<uint64_t>(dictionary),
        (unsigned long long)rpm<uint64_t>(proc::lib + v100::bones_dictionary_typeinfo),
        (unsigned long long)rpm<uint64_t>(proc::lib + v100::transform_typeinfo));
    const uint64_t entries = runtime ? rpm<uint64_t>(runtime + 0x18) : 0;
    const int count = runtime ? rpm<int>(runtime + 0x20) : 0;
    if (plausible(entries) && count > 0 && count <= 128) {
        for (int i = 0; i < count; ++i) {
            struct entry { int hash, next, key, padding; uint64_t value; } sample{};
            if (!mem_read(entries + v100::array_data + uint64_t(i)*sizeof(sample), &sample, sizeof(sample))) break;
            if (sample.hash < 0 || (sample.key != failure_bone && sample.key != 0 &&
                sample.key != 5 && sample.key != 6 && sample.key != 10)) continue;
            const uint64_t native = sample.value ? rpm<uint64_t>(sample.value + v100::unity_cached_ptr) : 0;
            access identity{};
            if (plausible(native)) mem_read(native + 0x28, &identity, sizeof(identity));
            diag::log("POSE", "bone=%d transform=0x%llx class=0x%llx native=0x%llx hierarchy=0x%llx index=%d",
                sample.key, (unsigned long long)sample.value, (unsigned long long)rpm<uint64_t>(sample.value),
                (unsigned long long)native, (unsigned long long)identity.hierarchy, identity.index);
        }
    }
}
inline bool read(uint64_t object, pose& output) {
    output = {};
    failure_bone = -1;
    failure_stage = "model / bindings type";
    const uint64_t model = player::find_part(object, rpm<uint64_t>(proc::lib + v100::model_typeinfo));
    const uint64_t bindings = model ? rpm<uint64_t>(model + 0x30) : 0;
    if (!object_type(bindings, rpm<uint64_t>(proc::lib + v100::character_bindings_typeinfo),
                     "CharacterBindings", "Axlebolt.Standoff.Gameplay.Features.Character")) return false;
    failure_stage = "BonesDictionary type";
    const uint64_t dictionary = rpm<uint64_t>(bindings + 0x20);
    if (!object_type(dictionary, rpm<uint64_t>(proc::lib + v100::bones_dictionary_typeinfo),
                     "BonesDictionary", "Axlebolt.Standoff.Gameplay.Features.Character")) return false;
    std::array<uint64_t, bone_ids.size()> transforms{}, native{};
    std::array<access, bone_ids.size()> accesses{};
    if (!read_bones(dictionary, transforms)) return false;
    failure_stage = "native bone TransformAccess";
    uint64_t hierarchy = 0;
    int maximum = 0;
    for (size_t bone = 0; bone < transforms.size(); ++bone) {
        if (!transforms[bone]) continue;
        failure_bone = bone_ids[bone];
        native[bone] = rpm<uint64_t>(transforms[bone] + v100::unity_cached_ptr);
        if (!plausible(native[bone]) || !mem_read(native[bone] + 0x28, &accesses[bone], sizeof(access)) ||
            !plausible(accesses[bone].hierarchy) || accesses[bone].index < 0 || accesses[bone].index > 8192)
            return false;
        if (!hierarchy) hierarchy = accesses[bone].hierarchy;
        if (hierarchy != accesses[bone].hierarchy) { failure_stage = "bones in different hierarchies"; return false; }
        maximum = std::max(maximum, accesses[bone].index);
    }
    failure_bone = -1;
    failure_stage = "hierarchy arrays";
    struct arrays { uint64_t entries, parents; };
    arrays source{}, check{};
    if (!mem_read(hierarchy + 0x18, &source, sizeof(source)) ||
        !plausible(source.entries) || !plausible(source.parents) || source.entries == source.parents) return false;

    // One shared hierarchy snapshot for all bones. Reuse storage on the render thread.
    // Its upper bound is 8193 * (2*48 + 2*4) bytes, regardless of corrupt input.
    static std::vector<int> parents, parents_check;
    static std::vector<player::TransformEntry> entries, entries_check;
    for (int attempt = 0; attempt < 2; ++attempt) {
        failure_stage = "parent topology / bounds";
        bool complete = false;
        for (int extension = 0; extension < 128; ++extension) {
            parents.resize(size_t(maximum) + 1);
            if (!mem_read(source.parents, parents.data(), parents.size() * sizeof(int))) return false;
            int needed = maximum;
            for (size_t bone = 0; bone < transforms.size(); ++bone) {
                if (!transforms[bone]) continue;
                int index = accesses[bone].index, depth = 0;
                while (index >= 0 && index <= maximum && depth++ < 128) {
                    const int next = parents[size_t(index)];
                    if (next < -1 || next > 8192 || next == index) return false;
                    needed = std::max(needed, next);
                    index = next;
                }
                if (depth >= 128) return false;
            }
            if (needed == maximum) { complete = true; break; }
            maximum = needed;
        }
        if (!complete) return false;
        entries.resize(parents.size()); entries_check.resize(parents.size());
        parents_check.resize(parents.size());
        failure_stage = "hierarchy snapshot unreadable / relocated";
        const size_t entry_bytes = entries.size() * sizeof(player::TransformEntry);
        if (!mem_read(source.entries, entries.data(), entry_bytes) ||
            !mem_read(source.parents, parents_check.data(), parents_check.size() * sizeof(int)) ||
            !mem_read(source.entries, entries_check.data(), entry_bytes) ||
            !mem_read(hierarchy + 0x18, &check, sizeof(check)) ||
            std::memcmp(&source, &check, sizeof(source)) != 0) return false;
        failure_stage = "bone identity / transform values";
        bool changed = false;
        pose sample{};
        for (size_t bone = 0; bone < transforms.size(); ++bone) {
            if (!transforms[bone]) continue;
            failure_bone = bone_ids[bone];
            access identity{};
            if (!mem_read(native[bone] + 0x28, &identity, sizeof(identity)) ||
                identity.hierarchy != hierarchy || identity.index != accesses[bone].index ||
                rpm<uint64_t>(transforms[bone] + v100::unity_cached_ptr) != native[bone]) return false;
            int index = identity.index;
            const auto& leaf = entries[size_t(index)];
            if (!player::entry_valid(leaf)) return false;
            Vector3 position(leaf.position.x, leaf.position.y, leaf.position.z);
            int depth = 0;
            while (index >= 0 && size_t(index) < entries.size() && depth++ < 128) {
                if (parents[size_t(index)] != parents_check[size_t(index)] ||
                    std::memcmp(&entries[size_t(index)], &entries_check[size_t(index)], sizeof(leaf)) != 0)
                    changed = true;
                const int parent = parents[size_t(index)];
                if (parent == -1) break;
                if (parent < 0 || size_t(parent) >= entries.size()) return false;
                const auto& ancestor = entries[size_t(parent)];
                if (!player::entry_valid(ancestor)) return false;
                position = player::rotate(ancestor.rotation,
                    Vector3(position.x * ancestor.scale.x, position.y * ancestor.scale.y, position.z * ancestor.scale.z))
                    + Vector3(ancestor.position.x, ancestor.position.y, ancestor.position.z);
                index = parent;
            }
            if (depth >= 128 || !projection_math::finite_position(position)) return false;
            sample.points[bone] = position; sample.present[bone] = true;
        }
        if (changed) { failure_stage = "animation changed during both snapshots"; continue; }
        failure_stage = "bindings replaced during sample";
        if (rpm<uint64_t>(model + 0x30) != bindings || rpm<uint64_t>(bindings + 0x20) != dictionary) return false;
        sample.position = sample.points[0];
        sample.bindings = bindings;
        failure_stage = "none";
        failure_bone = -1;
        output = sample;
        return true;
    }
    return false;
}

inline bool project_box(const pose& model, const matrix& view, const matrix& lens,
                        float width, float height, screen_box& output) noexcept {
    output = {};
    if (!model.present[0] || !model.present[5] || !model.present[6] || !model.present[10]) return false;
    float left = std::numeric_limits<float>::max(), top = left;
    float right = -left, bottom = -left;
    for (size_t bone = 0; bone < model.points.size(); ++bone) {
        if (!model.present[bone]) continue;
        Vector3 point = model.points[bone];
        if (bone_ids[bone] == 10) point.y += .15f;
        if (bone_ids[bone] == 5 || bone_ids[bone] == 6 || bone_ids[bone] == 19 || bone_ids[bone] == 20)
            point.y -= .07f;
        float x, y;
        if (!projection_math::project(point, view, lens, width, height, x, y)) return false;
        left = std::min(left, x); right = std::max(right, x);
        top = std::min(top, y); bottom = std::max(bottom, y);
    }
    const float box_height = bottom - top;
    if (box_height < 2.f || box_height > height * 3.f) return false;
    const float padding = std::max(2.f, box_height * .06f);
    left -= padding; right += padding;
    if (right < 0 || left > width || bottom < 0 || top > height) return false;
    output = {left, top, right, bottom};
    return true;
}
} // namespace model_pose

#pragma once
// Tiger-engine character skeleton blocks (Marathon 249798 + Destiny 2 style). Two layouts exist:
//   0 = the Marathon instance block found in the actor heap window:
//         int64 count @+0x18, uint64 bone-array ptr @+0x28, world quat @+0x30, world pos @+0x40;
//         bones = count x 32-byte records [quat 4f, local x,y,z,1] at the pointer.
//   1 = the Destiny 2 style inline skeleton component (handle-pool / component record):
//         root quat @+0xB0, root pos @+0xC0, uint32 bone count @+0x140,
//         bone records inline at +0x180, stride 0x20 (same [quat, local x,y,z,1] record).
// Both use world bone = root pos + qrot(root quat, local pos). Everything here is pure and portable.
#include "baseline/games/skeleton_scan.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace baseline::tiger {
struct RigView {
    int layout = -1;              // 0 = instance block, 1 = inline component
    std::int64_t count = 0;
    std::uint64_t bone_ptr = 0;   // layout 0 only
    std::array<float, 4> quat{};
    std::array<float, 3> pos{};
};

inline bool unit_quat4(const float q[4]) {
    const double n = double(q[0]) * q[0] + double(q[1]) * q[1] + double(q[2]) * q[2] + double(q[3]) * q[3];
    return std::isfinite(n) && n > 0.95 && n < 1.05;
}
inline bool plausible_root(const float p[3]) {
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    return std::fabs(p[0]) < 4000.f && std::fabs(p[1]) < 4000.f && std::fabs(p[2]) < 4000.f;
}
inline bool ptrish(std::uint64_t q) { return q >= 0x10000ULL && q < 0x800000000000ULL; }

inline bool parse_instance(const std::uint8_t *b, std::size_t len, RigView &v) {
    if (len < 0x50) return false;
    std::int64_t count = 0;
    std::memcpy(&count, b + 0x18, 8);
    if (count < 10 || count > 300) return false;
    std::uint64_t ptr = 0;
    std::memcpy(&ptr, b + 0x28, 8);
    if (ptr && !ptrish(ptr)) return false;
    float q[4];
    std::memcpy(q, b + 0x30, 16);
    if (!unit_quat4(q)) return false;
    float p[3];
    std::memcpy(p, b + 0x40, 12);
    if (!plausible_root(p)) return false;
    v.layout = 0;
    v.count = count;
    v.bone_ptr = ptr;
    for (int i = 0; i < 4; ++i) v.quat[std::size_t(i)] = q[i];
    for (int i = 0; i < 3; ++i) v.pos[std::size_t(i)] = p[i];
    return true;
}

inline constexpr std::size_t inline_quat_off = 0xB0, inline_pos_off = 0xC0, inline_count_off = 0x140, inline_bones_off = 0x180,
                              bone_stride = 0x20;
inline std::size_t inline_size(std::int64_t count) { return inline_bones_off + std::size_t(count) * bone_stride; }

inline bool parse_inline(const std::uint8_t *b, std::size_t len, RigView &v) {
    if (len < inline_bones_off + bone_stride) return false;
    std::uint32_t count = 0;
    std::memcpy(&count, b + inline_count_off, 4);
    if (count < 10 || count > 300) return false;
    // the header alone is enough to recognise the block; joints_14 needs the full record array
    float q[4];
    std::memcpy(q, b + inline_quat_off, 16);
    if (!unit_quat4(q)) return false;
    float p[3];
    std::memcpy(p, b + inline_pos_off, 12);
    if (!plausible_root(p)) return false;
    float bq[4];
    std::memcpy(bq, b + inline_bones_off, 16); // first bone record quat must be unit
    if (!unit_quat4(bq)) return false;
    v.layout = 1;
    v.count = count;
    v.bone_ptr = 0;
    for (int i = 0; i < 4; ++i) v.quat[std::size_t(i)] = q[i];
    for (int i = 0; i < 3; ++i) v.pos[std::size_t(i)] = p[i];
    return true;
}

// layout 2 = D2-style component whose BONES field (+0x180) is a pointer to count x 32-byte records
// instead of inline records (the published listings do not say which interpretation is used).
inline bool parse_inline_pointer(const std::uint8_t *b, std::size_t len, RigView &v) {
    if (len < inline_bones_off + 8) return false;
    std::uint32_t count = 0;
    std::memcpy(&count, b + inline_count_off, 4);
    if (count < 10 || count > 300) return false;
    float q[4];
    std::memcpy(q, b + inline_quat_off, 16);
    if (!unit_quat4(q)) return false;
    float p[3];
    std::memcpy(p, b + inline_pos_off, 12);
    if (!plausible_root(p)) return false;
    std::uint64_t ptr = 0;
    std::memcpy(&ptr, b + inline_bones_off, 8);
    if (!ptrish(ptr)) return false;
    v.layout = 2;
    v.count = count;
    v.bone_ptr = ptr;
    for (int i = 0; i < 4; ++i) v.quat[std::size_t(i)] = q[i];
    for (int i = 0; i < 3; ++i) v.pos[std::size_t(i)] = p[i];
    return true;
}

// 1 = inline component, 2 = D2-style component with bone-array pointer, 0 = instance/pose block,
// -1 = not a skeleton block.
inline int detect(const std::uint8_t *b, std::size_t len, RigView &v) {
    if (parse_inline(b, len, v)) return 1;
    if (parse_inline_pointer(b, len, v)) return 2;
    if (parse_instance(b, len, v)) return 0;
    return -1;
}

// World-space bones for a view. layout 0: `bones` points at the bone array (count x 32 B);
// layout 1: `bones` points at the inline records (buffer + inline_bones_off).
inline std::vector<skeleton::Vec3> world_bones(const RigView &v, const std::uint8_t *bones, std::size_t bones_len) {
    std::vector<skeleton::Vec3> out;
    if (v.count <= 0 || bones_len < std::size_t(v.count) * bone_stride) return out;
    out.reserve(std::size_t(v.count));
    for (std::int64_t i = 0; i < v.count; ++i) {
        float p[4];
        std::memcpy(p, bones + std::size_t(i) * bone_stride + 16, 16);
        const skeleton::Vec3 r = skeleton::qrot(v.quat, {p[0], p[1], p[2]});
        out.push_back({v.pos[0] + r.x, v.pos[1] + r.y, v.pos[2] + r.z});
    }
    return out;
}

inline std::optional<std::array<skeleton::Vec3, 14>> joints_14(const RigView &v, const std::uint8_t *bones, std::size_t bones_len) {
    const auto wb = world_bones(v, bones, bones_len);
    if (wb.size() != std::size_t(v.count)) return std::nullopt;
    return skeleton::to_14_joints(wb, v.count);
}
} // namespace baseline::tiger

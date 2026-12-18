#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace baseline::skeleton {

// Marathon 249798 skeleton-instance layout (snap9 + live-validated):
//   struct @ pos_addr - 0x40:
//     +0x18  int64 count N (e.g. 81)
//     +0x28  uint64 ptr -> N x 32-byte records [unit quat (4f)][pos x,y,z,1.0]
//     +0x30  world quat (x,y,z,w)
//     +0x40  world pos (x,y,z,1.0)  == camera XY, z-1.5 for the local player
//   world bone = world_pos + qrot(world_quat, local_pos)

struct Vec3 { double x{}, y{}, z{}; };

struct InstanceView {
    std::uint64_t bone_array{};
    std::int64_t count{};
    std::array<float, 4> world_quat{};
    Vec3 world_pos{};
};

inline bool unit_quat(const float *q) {
    const double n = double(q[0]) * q[0] + double(q[1]) * q[1] + double(q[2]) * q[2] + double(q[3]) * q[3];
    return n > 0.95 && n < 1.05;
}

// buf = the 0x50 bytes read from (pos_addr - 0x40) where pos_addr is the address
// of the w=1.0 position float4 found by the instance scan.
inline std::optional<InstanceView> parse_instance(const std::uint8_t *buf, std::size_t len) {
    if (len < 0x50) return std::nullopt;
    InstanceView v{};
    std::memcpy(&v.count, buf + 0x18, 8);
    if (v.count < 10 || v.count > 300) return std::nullopt;
    std::memcpy(&v.bone_array, buf + 0x28, 8);
    std::memcpy(v.world_quat.data(), buf + 0x30, 16);
    if (!unit_quat(v.world_quat.data())) return std::nullopt;
    // The instance stores three f32 (x,y,z,1.0); Vec3 is double, so convert rather than memcpy.
    float wp[3];
    std::memcpy(wp, buf + 0x40, 12);
    if (!std::isfinite(wp[0]) || !std::isfinite(wp[1]) || !std::isfinite(wp[2])) return std::nullopt;
    v.world_pos = {double(wp[0]), double(wp[1]), double(wp[2])};
    return v;
}

inline Vec3 qrot(const std::array<float, 4> &q, const Vec3 &v) {
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double tx = 2.0 * (y * v.z - z * v.y);
    const double ty = 2.0 * (z * v.x - x * v.z);
    const double tz = 2.0 * (x * v.y - y * v.x);
    return {v.x + w * tx + (y * tz - z * ty),
            v.y + w * ty + (z * tx - x * tz),
            v.z + w * tz + (x * ty - y * tx)};
}

// bones = count x 32-byte [quat(4f), pos(4f)] records. Returns world positions.
inline std::vector<Vec3> world_bones(const InstanceView &inst, const std::uint8_t *bones, std::size_t len) {
    std::vector<Vec3> out;
    if (inst.count <= 0 || len < std::size_t(inst.count) * 32) return out;
    out.reserve(std::size_t(inst.count));
    for (std::int64_t i = 0; i < inst.count; ++i) {
        float p[4];
        std::memcpy(p, bones + std::size_t(i) * 32 + 16, 16);
        const Vec3 r = qrot(inst.world_quat, {p[0], p[1], p[2]});
        out.push_back({inst.world_pos.x + r.x, inst.world_pos.y + r.y, inst.world_pos.z + r.z});
    }
    return out;
}

// GojiWare 14-joint contract (order matches baseline::bone_parents / bone_names).
// Indices derived from the snap9 local rig height/lateral heuristic (docs/marathon-joints-14.txt).
// This is the base layout shared by the 81-, 88- and 103-bone rigs; the rig kinds differ only in
// how many extra finger/prop bones are inserted at index 22..25 and after the hand chain.
inline constexpr std::array<int, 14> joint_bone_index =
    {6, 12, 17, 1, 18, 21, 2, 14, 20, 74, 8, 29, 7, 28}; // pelvis, chest, neck, head, l_sh, l_el, l_hand, r_sh, r_el, r_hand, l_knee, l_foot, r_knee, r_foot

// Per-rig-kind 14-joint table. Live and snap9 samples show the 85-bone rig carries 2 extra bones
// at index 22..27 and the 96-bone rig 4 extra bones at 22..29; every bone index >= 26 (hips, feet,
// arms, hands: r_hand, l_foot, r_foot ...) is shifted by that amount. Examples (85 / 96):
//   r_hand 74 -> 76 / 78, l_foot 29 -> 31 / 33, r_foot 28 -> 30 / 32, while pelvis 6, chest 12,
//   neck 17, head 1, shoulders 18/14, elbows 21/20, hands 2, knees 8/7 stay put.
// 81 / 88 / 103 use the base table (verified: 88-bone 1.66 m live rigs have feet at 28/29, hand at
// 74; 103-bone live rig matches the base table; 96-bone snap9 rigs under the base table put the
// feet at 1.26-1.29 m instead of the ground). Unknown counts fall back to the base table and the
// pose check in skeleton_feed.hpp rejects implausible results.
inline std::array<int, 14> joint_bone_index_for(std::int64_t count) {
    int shift = 0;
    if (count == 85) shift = 2;
    else if (count == 96) shift = 4;
    std::array<int, 14> out{};
    for (std::size_t j = 0; j < 14; ++j)
        out[j] = joint_bone_index[j] < 26 ? joint_bone_index[j] : joint_bone_index[j] + shift;
    return out;
}

inline std::array<Vec3, 14> to_14_joints(const std::vector<Vec3> &world, std::int64_t count = 0) {
    const auto map = joint_bone_index_for(count > 0 ? count : static_cast<std::int64_t>(world.size()));
    std::array<Vec3, 14> out{};
    for (std::size_t j = 0; j < 14; ++j) {
        const int idx = map[j];
        if (idx >= 0 && std::size_t(idx) < world.size()) out[j] = world[std::size_t(idx)];
    }
    return out;
}

// One-shot helper for the acquisition loop: struct_buf = 0x50 bytes at the
// candidate's (pos_addr - 0x40); bones = count*32 bytes read from the instance's
// bone-array pointer. Returns the 14 named joints (world space), or empty.
inline std::optional<std::array<Vec3, 14>> compose_14_joints(const std::uint8_t *struct_buf, std::size_t struct_len,
                                                            const std::uint8_t *bones, std::size_t bones_len) {
    const auto inst = parse_instance(struct_buf, struct_len);
    if (!inst) return std::nullopt;
    const auto wb = world_bones(*inst, bones, bones_len);
    if (wb.size() != std::size_t(inst->count)) return std::nullopt;
    return to_14_joints(wb, inst->count);
}

} // namespace baseline::skeleton

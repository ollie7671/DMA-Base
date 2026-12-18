#include "baseline/games/skeleton_feed.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("Check failed: ")+ #x); } while(false)
using namespace baseline;

namespace {
class MapDriver final : public ScatterDriver {
public:
    std::map<Address, std::vector<std::uint8_t>> blocks;
    bool open() noexcept override { return true; }
    bool prepare(Read &r) noexcept override {
        auto it = blocks.upper_bound(r.address);
        if (it == blocks.begin()) return false;
        --it;
        const std::size_t off = static_cast<std::size_t>(r.address - it->first);
        if (off + r.size > it->second.size()) return false;
        std::memcpy(r.data.data(), it->second.data() + off, r.size);
        r.received = r.size;
        return true;
    }
    bool execute() noexcept override { return true; }
    bool clear() noexcept override { return true; }
    void close() noexcept override {}
};

bool near(double a, double b, double eps = 1e-6) { return std::abs(a - b) <= eps; }
}

int main() {
    try {
        constexpr Address kStruct = 0x1BAD1CA0800; // pos float4 at +0x40 = 0x1BAD1CA0840
        constexpr Address kBones = 0x1BAD5000000;
        const std::array<float, 3> wp{12.5f, -34.25f, 6.75f};
        const double angle = 3.14159265358979323846 / 2; // 90 deg about Z: (x,y,z) -> (-y,x,z)
        const std::array<float, 4> wq{0.f, 0.f, float(std::sin(angle / 2)), float(std::cos(angle / 2))};
        auto auto_driver = std::make_unique<MapDriver>();
        auto *map = auto_driver.get();
        map->blocks[0x1BAD1CA0000ULL] = std::vector<std::uint8_t>(0x100000, 0);
        map->blocks[kBones] = std::vector<std::uint8_t>(81 * 32, 0);
        auto &inst = map->blocks[0x1BAD1CA0000ULL];
        const std::size_t base_off = static_cast<std::size_t>(kStruct - 0x1BAD1CA0000ULL);
        std::int64_t count = 81;
        std::memcpy(inst.data() + base_off + 0x18, &count, 8);
        std::uint64_t bone_ptr = kBones;
        std::memcpy(inst.data() + base_off + 0x28, &bone_ptr, 8);
        std::memcpy(inst.data() + base_off + 0x30, wq.data(), 16);
        std::memcpy(inst.data() + base_off + 0x40, wp.data(), 12);
        const float one = 1.0f;
        std::memcpy(inst.data() + base_off + 0x4C, &one, 4);
        auto local = [](int i) { return std::array<double, 3>{i * 0.01, i * 0.02, i * 0.03}; };
        auto &bones = map->blocks[kBones];
        for (int i = 0; i < 81; ++i) {
            const float q[4] = {0, 0, 0, 1};
            std::memcpy(bones.data() + i * 32, q, 16);
            const auto l = local(i);
            const float p[4] = {float(l[0]), float(l[1]), float(l[2]), 1.f};
            std::memcpy(bones.data() + i * 32 + 16, p, 16);
        }
        auto expected = [&](int bone) {
            const auto l = local(bone);
            const auto r = skeleton::qrot(wq, {l[0], l[1], l[2]});
            return skeleton::Vec3{double(wp[0]) + r.x, double(wp[1]) + r.y, double(wp[2]) + r.z};
        };

        // parse_instance must convert the three f32 world-position words (not raw-copy 12 bytes into doubles).
        const auto view = skeleton::parse_instance(inst.data() + base_off, 0x50);
        CHECK(view.has_value());
        CHECK(view->count == 81 && view->bone_array == kBones);
        CHECK(near(view->world_pos.x, wp[0]) && near(view->world_pos.y, wp[1]) && near(view->world_pos.z, wp[2]));
        CHECK(near(view->world_quat[3], wq[3]));

        const auto joints = skeleton::compose_14_joints(inst.data() + base_off, 0x50, bones.data(), bones.size());
        CHECK(joints.has_value());
        for (std::size_t j = 0; j < 14; ++j) {
            const auto e = expected(skeleton::joint_bone_index[j]);
            CHECK(near((*joints)[j].x, e.x) && near((*joints)[j].y, e.y) && near((*joints)[j].z, e.z));
        }
        // World rotation applied: bone 1 local (0.01,0.02,0.03) -> rotated (-0.02,0.01,0.03).
        CHECK(near((*joints)[3].x, double(wp[0]) - 0.02) && near((*joints)[3].y, double(wp[1]) + 0.01) && near((*joints)[3].z, double(wp[2]) + 0.03));

        // Bad inputs are rejected: no bone array bytes, non-unit quat, wrong w.
        CHECK(!skeleton::compose_14_joints(inst.data() + base_off, 0x50, bones.data(), 100).has_value());
        auto broken = inst;
        const float bad_q[4] = {3, 0, 0, 1};
        std::memcpy(broken.data() + base_off + 0x30, bad_q, 16);
        CHECK(!skeleton::parse_instance(broken.data() + base_off, 0x50).has_value());

        // End-to-end feed scan through a Backend: ground point (cam XY, z-1.5) matches the instance pos.
        Backend backend(std::move(auto_driver));
        Snapshot snap;
        const auto regions = skeleton::live_regions();
        CHECK(regions.size() == 4);
        skeleton::dbg_calls = skeleton::dbg_reads_ok = skeleton::dbg_reads_fail = skeleton::dbg_hits = 0;
        CHECK(skeleton::scan_publish(snap, backend, regions, wp[0], wp[1], wp[2]));
        CHECK(skeleton::dbg_hits == 1 && skeleton::dbg_reads_ok + skeleton::dbg_reads_fail >= 1);
        CHECK(snap.entities.size() == 1);
        const auto &e = snap.entities[0];
        CHECK(e.id == 0x534B454C && e.label == "skeleton" && e.bones.size() == 14);
        CHECK(near(e.head.x, expected(1).x) && near(e.head.z, expected(1).z));
        CHECK(near(e.feet.x, expected(29).x) && near(e.feet.y, expected(29).y));
        // A far-away ground point publishes nothing.
        Snapshot miss;
        CHECK(!skeleton::scan_publish(miss, backend, regions, 999.0, 999.0, 999.0));
        CHECK(miss.entities.empty());
        std::cout << "PASS: skeleton instance parse (f32 world pos), quat world transform, 81->14 joints, feed scan, rejections\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

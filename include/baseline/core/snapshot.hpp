#pragma once
#include "baseline/core/memory.hpp"
#include <atomic>
#include <cmath>
#include <optional>
#include <string>

namespace baseline {
struct Vec3 { double x{},y{},z{}; };
struct Point { double x{},y{}; };
struct Matrix { std::array<float,16> m{}; }; // row-major, clip = M * [x,y,z,1]
// Explicit normalized skeleton contract; positions are world-space, not engine transforms.
inline constexpr std::array<int,14> bone_parents{-1,0,1,2,2,4,5,2,7,8,0,10,0,12};
inline constexpr std::array<const char*,14> bone_names{"pelvis","chest","neck","head","left_shoulder","left_elbow","left_hand","right_shoulder","right_elbow","right_hand","left_knee","left_foot","right_knee","right_foot"};
inline bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
// Entity category: set by the adapter from live evidence (Marathon skeleton feed: rig bone count).
enum class EntityKind : std::uint8_t { Player = 0, AI = 1, Loot = 2 };
inline const char* entity_kind_name(EntityKind k){return k==EntityKind::AI?"AI":k==EntityKind::Loot?"Loot":"Player";}
struct Entity { std::uint64_t id{}; Vec3 feet, head; std::string label; std::string name; float health{}, shield{}; bool downed=false; std::vector<Vec3> bones; EntityKind kind=EntityKind::Player; std::uint16_t rig_bones{}; bool team=false; std::uint32_t team_id{}; }; Vec3 feet, head; std::string label; std::string name; float health{}, shield{}; bool downed=false; // stat-table fields (0..1 health/shield, downed flag) std::vector<Vec3> bones; EntityKind kind=EntityKind::Player; std::uint16_t rig_bones{}; bool team=false; std::uint32_t team_id{}; // PlayerArray slot +0x130 (squad id) std::uint32_t team_id{}; // squad/team id (PlayerArray slot +0x130)
    // Loot / item fields (kind == EntityKind::Loot): ref loot_defs hash / item id, category 0..4
    // (0xFF = unresolved), tier 0..5, loose item vs container/object, opened flag.
    std::uint32_t def{}, item_id{}; std::uint8_t category=0xFF, tier{}; bool is_item=false, opened=false; };
struct Snapshot {
    bool process_connected{}, world_ready{};
    std::uint64_t generation{}, sequence{};
    std::chrono::steady_clock::time_point captured=std::chrono::steady_clock::now();
    Matrix view_projection;
    std::vector<Entity> entities;
    Telemetry telemetry;
    std::string status;
    double sample_ms{};
    unsigned rejected_skeletons{};
};
inline std::optional<Point> project(Vec3 p, const Matrix& matrix, double width, double height) {
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||width<=0||height<=0) return {};
    const auto& m=matrix.m;
    const double x=m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3];
    const double y=m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7];
    const double w=m[12]*p.x+m[13]*p.y+m[14]*p.z+m[15];
    if(!std::isfinite(w)||w<=1e-5||!std::isfinite(x)||!std::isfinite(y)) return {};
    // Conservative viewport clipping; near-plane depth convention is adapter-specific.
    if(std::abs(x/w)>1 || std::abs(y/w)>1) return {};
    return Point{(x/w+1)*width/2,(1-y/w)*height/2};
}
class Mailbox {
    std::shared_ptr<const Snapshot> latest_;
public:
    void publish(Snapshot s) { std::atomic_store(&latest_, std::make_shared<const Snapshot>(std::move(s))); }
    std::shared_ptr<const Snapshot> latest() const { return std::atomic_load(&latest_); }
};
class GameAdapter {
public:
    virtual ~GameAdapter()=default;
    virtual Snapshot sample(Backend&, Address module_base)=0;
    virtual void reset(std::uint64_t generation)=0;
};
}

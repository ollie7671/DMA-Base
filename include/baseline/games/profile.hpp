#pragma once
#include "baseline/core/snapshot.hpp"
#include "json.hpp"
#include <fstream>
#include <limits>

namespace baseline {
using Json=nlohmann::json;
inline std::uint64_t number(const Json& value) {
    if(value.is_number_unsigned()) return value.get<std::uint64_t>();
    if(value.is_number_integer()) {
        auto v=value.get<std::int64_t>(); if(v>=0) return static_cast<std::uint64_t>(v);
    }
    if(value.is_string()) {
        const auto s=value.get<std::string>();
        if(s.empty() || s[0]=='-' || s[0]=='+') throw std::invalid_argument("Invalid unsigned offset");
        auto first=s.find_first_not_of("0123456789abcdefABCDEFxX");
        if(first!=std::string::npos) throw std::invalid_argument("Invalid characters in offset");
        std::size_t end=0; auto v=std::stoull(s,&end,(s.size()>2 && s[0]=='0' && (s[1]=='x'||s[1]=='X'))?16:10);
        if(end==s.size()) return v;
    }
    throw std::invalid_argument("Offsets must be unsigned integers or hex strings");
}
inline Address add(Address base,std::uint64_t offset) {
    constexpr Address limit=0x800000000000ULL;
    if(base>=limit || offset>=limit-base) throw std::runtime_error("Address overflow");
    return base+offset;
}
struct Profile {
    std::string process,module,build,source,adapter="flat-records-v1";
    std::optional<std::uint64_t> bones;
    bool ready{},fixture{};
    std::uint64_t root_rva{},array_data{},array_count{},matrix{},stride{},position{},health{};
    unsigned max_entities=512;
    double head_height=1.8;
};
inline Profile parse_profile(const Json& j) {
    if(j.at("schema_version")!=1 || (j.at("adapter")!="flat-records-v1" && j.at("adapter")!="flat-records-v2")) throw std::invalid_argument("Unsupported profile schema/adapter");
    Profile p; p.adapter=j.at("adapter").get<std::string>();
    p.process=j.at("process").get<std::string>(); p.module=j.at("module").get<std::string>();
    p.build=j.at("build").get<std::string>(); p.source=j.at("source").get<std::string>();
    p.ready=j.at("ready").get<bool>(); p.fixture=j.value("fixture",false);
    p.root_rva=number(j.at("globals").at("root_pointer_rva"));
    const auto& m=j.at("members");
    p.array_data=number(m.at("root.array_data")); p.array_count=number(m.at("root.array_count")); p.matrix=number(m.at("root.view_projection"));
    p.stride=number(m.at("record.stride")); p.position=number(m.at("record.position_f64x3")); p.health=number(m.at("record.health_f32"));
    const auto count=number(j.at("limits").at("max_entities"));
    p.head_height=j.at("coordinates").at("head_height").get<double>();
    if(p.process.empty()||p.module.empty()||p.build.empty()||p.source.empty()) throw std::invalid_argument("Missing identity/provenance");
    if(count==0||count>4096) throw std::invalid_argument("max_entities must be 1..4096");
    p.max_entities=static_cast<unsigned>(count);
    if(p.stride<24||p.stride>4096||p.position>p.stride-24||p.health>p.stride-4||p.stride*count>1048576)
        throw std::invalid_argument("Invalid record layout or read limit");
    if(p.adapter=="flat-records-v2") {
        if(j.at("skeleton").at("layout")!="goji-humanoid14-world-f64-v1") throw std::invalid_argument("Unsupported skeleton layout");
        p.bones=number(m.at("record.bones_f64x3"));
        const auto bytes=bone_parents.size()*sizeof(Vec3);
        if(p.stride<bytes || *p.bones>p.stride-bytes) throw std::invalid_argument("Skeleton exceeds record stride");
    }
    if(!std::isfinite(p.head_height)||p.head_height<=0||p.head_height>10000) throw std::invalid_argument("Invalid head height");
    if(p.root_rva>0xffffffffULL||p.array_data>0x100000||p.array_count>0x100000||p.matrix>0x100000)
        throw std::invalid_argument("Offset exceeds baseline limits");
    return p;
}
inline Profile load_profile(const std::string& path) {
    std::ifstream in(path); if(!in) throw std::runtime_error("Cannot open profile: "+path);
    Json j; in>>j; return parse_profile(j);
}
// Example layout only: NOT Unreal actor enumeration or Unity transforms.
class FlatRecordAdapter final : public GameAdapter {
    Profile profile_; std::uint64_t generation_{1},sequence_{};
public:
    explicit FlatRecordAdapter(Profile p):profile_(std::move(p)) {}
    void reset(std::uint64_t g) override { generation_=g; sequence_=0; }
    Snapshot sample(Backend& backend,Address base) override {
        const auto started=std::chrono::steady_clock::now();
        Snapshot s; s.process_connected=true; s.generation=generation_; s.sequence=++sequence_;
        try {
            if(!profile_.ready) throw std::runtime_error("Profile is a template; populate and validate it first");
            std::vector<Read> root{{add(base,profile_.root_rva),8}};
            backend.read_many(root,Phase::Discovery);
            if(!root[0].ok()) throw std::runtime_error("Root pointer read failed");
            const auto r=root[0].value<Address>();
            if(!valid_span(r,1)) throw std::runtime_error("World/root unavailable");
            std::vector<Read> headers{{add(r,profile_.array_data),8},{add(r,profile_.array_count),4}};
            backend.read_many(headers,Phase::Discovery);
            if(!headers[0].ok()||!headers[1].ok()) throw std::runtime_error("Entity array header unreadable");
            const auto count=headers[1].value<std::int32_t>();
            if(count<0||static_cast<unsigned>(count)>profile_.max_entities) throw std::runtime_error("Entity count exceeds profile limit; no silent truncation");
            const auto data=headers[0].value<Address>();
            std::vector<Read> camera{{add(r,profile_.matrix),64}};
            backend.read_many(camera,Phase::Camera);
            if(!camera[0].ok()) throw std::runtime_error("Camera unreadable");
            s.view_projection=camera[0].value<Matrix>();
            float max_value=0;
            for(auto v:s.view_projection.m) { if(!std::isfinite(v)) throw std::runtime_error("Invalid camera matrix"); max_value=std::max(max_value,std::abs(v)); }
            if(max_value<1e-8) throw std::runtime_error("Empty camera matrix");
            if(count) {
                std::vector<Read> records{{data,static_cast<std::uint32_t>(count*profile_.stride)}};
                backend.read_many(records,Phase::Position);
                if(!records[0].ok()) throw std::runtime_error("Entity records unreadable");
                for(int i=0;i<count;++i) {
                    const auto* row=records[0].data.data()+i*profile_.stride;
                    Entity e; e.id=add(data,i*profile_.stride);
                    std::memcpy(&e.feet,row+profile_.position,sizeof(Vec3));
                    std::memcpy(&e.health,row+profile_.health,sizeof(float));
                    if(!std::isfinite(e.feet.x)||!std::isfinite(e.feet.y)||!std::isfinite(e.feet.z)||!std::isfinite(e.health)) continue;
                    e.head=e.feet; e.head.z+=profile_.head_height;
                    if(profile_.bones) {
                        e.bones.resize(bone_parents.size());
                        std::memcpy(e.bones.data(),row+*profile_.bones,e.bones.size()*sizeof(Vec3));
                        if(std::all_of(e.bones.begin(),e.bones.end(),[](Vec3 v){return finite(v);})) e.head=e.bones[3];
                        else {e.bones.clear();++s.rejected_skeletons;}
                    }
                    e.label="Entity "+std::to_string(i); s.entities.push_back(std::move(e));
                }
            }
            s.world_ready=true; s.status=profile_.adapter;
        } catch(const std::exception& e) { s.entities.clear(); s.status=e.what(); }
        s.telemetry=backend.telemetry(); s.captured=std::chrono::steady_clock::now(); s.sample_ms=std::chrono::duration<double,std::milli>(s.captured-started).count(); return s;
    }
};
}

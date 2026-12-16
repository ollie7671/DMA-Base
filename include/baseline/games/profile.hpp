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
    struct Chained;
    std::shared_ptr<Chained> chained;
};
// Generic pointer-chain + entity-source layout (chained-records-v1).
// Each root is a module-relative RVA holding a pointer to the first object.
// Every hop loads a pointer at object + hop; field offsets are relative to the
// final object. Camera view/projection use the shared row-vector convention.
enum class FieldType { F32,F64,Vec3F32,Vec3F64 };
inline std::uint64_t field_size(FieldType type) {
    switch(type) {
        case FieldType::F32:return 4; case FieldType::F64:return 8;
        case FieldType::Vec3F32:return 12; case FieldType::Vec3F64:return 24;
    }
    throw std::invalid_argument("Unknown field type");
}
struct FieldRef {
    std::optional<std::uint64_t> pointer_offset;
    std::uint64_t offset{};
    FieldType type{FieldType::F32};
};
struct ChainRoot {
    std::uint64_t root_rva{};
    std::vector<std::uint64_t> hops;
};
struct Profile::Chained {
    ChainRoot camera;
    std::uint64_t view_offset{},projection_offset{};
    ChainRoot world;
    std::uint64_t array_data{},array_count{};
    bool array_pointers{true};
    std::uint64_t array_stride{8};
    FieldRef position;
    std::optional<FieldRef> health;
    unsigned max_scan{4096};
};
inline std::uint64_t nullable_number(const Json& value) {
    if(value.is_null()) return 0;
    return number(value);
}
inline ChainRoot parse_chain_root(const Json& j) {
    ChainRoot r; r.root_rva=nullable_number(j.at("root_rva"));
    if(r.root_rva>0xffffffffULL) throw std::invalid_argument("Root RVA exceeds baseline limits");
    const auto& hops=j.at("hops");
    if(!hops.is_array()||hops.size()>8) throw std::invalid_argument("Pointer chain must contain at most eight hops");
    for(const auto& item:hops) {
        auto hop=number(item); if(hop>0x100000) throw std::invalid_argument("Pointer hop offset exceeds baseline limits");
        r.hops.push_back(hop);
    }
    return r;
}
inline FieldType parse_field_type(const std::string& name,bool vector) {
    if(vector) {
        if(name=="f32x3") return FieldType::Vec3F32;
        if(name=="f64x3") return FieldType::Vec3F64;
    } else {
        if(name=="f32") return FieldType::F32;
        if(name=="f64") return FieldType::F64;
    }
    throw std::invalid_argument("Unsupported field type: "+name);
}
inline FieldRef parse_field_ref(const Json& j,bool vector) {
    FieldRef f;
    if(j.contains("pointer_offset")&&!j.at("pointer_offset").is_null()) {
        f.pointer_offset=number(j.at("pointer_offset"));
        if(*f.pointer_offset+8>0x100000) throw std::invalid_argument("Field pointer offset exceeds baseline limits");
    }
    auto type=parse_field_type(j.at("type").get<std::string>(),vector);
    f.offset=nullable_number(j.at("offset"));
    if(f.offset+field_size(type)>0x100000) throw std::invalid_argument("Field offset exceeds baseline limits");
    f.type=type;
    return f;
}
inline void parse_chained(const Json& j,Profile& p) {
    auto c=std::make_shared<Profile::Chained>();
    const auto& cam=j.at("camera");
    c->camera=parse_chain_root(cam);
    c->view_offset=nullable_number(cam.at("view_offset")); c->projection_offset=nullable_number(cam.at("projection_offset"));
    if(c->view_offset+64>0x100000||c->projection_offset+64>0x100000)
        throw std::invalid_argument("Camera matrix offset exceeds baseline limits");
    const auto& w=j.at("world");
    c->world=parse_chain_root(w);
    c->array_data=nullable_number(w.at("array_data")); c->array_count=nullable_number(w.at("array_count"));
    if(c->array_data>0x100000||c->array_count>0x100000)
        throw std::invalid_argument("Entity array offset exceeds baseline limits");
    const auto storage=w.at("array_storage").get<std::string>();
    if(storage=="pointers") c->array_pointers=true;
    else if(storage=="inline") c->array_pointers=false;
    else throw std::invalid_argument("array_storage must be pointers or inline");
    c->array_stride=nullable_number(w.at("array_stride"));
    if(c->array_stride>4096||(c->array_pointers?c->array_stride<8:c->array_stride<1))
        throw std::invalid_argument("Invalid entity array stride");
    const auto& limits=j.at("limits");
    if(limits.contains("max_scan")) {
        const auto scan=number(limits.at("max_scan"));
        if(scan==0||scan>4096) throw std::invalid_argument("max_scan must be 1..4096");
        c->max_scan=static_cast<unsigned>(scan);
    }
    if(c->array_stride*c->max_scan>1048576) throw std::invalid_argument("Entity array read exceeds baseline limit");
    c->position=parse_field_ref(w.at("position"),true);
    if(w.contains("health")&&!w.at("health").is_null()) c->health=parse_field_ref(w.at("health"),false);
    if(!c->array_pointers) {
        auto fits=[&](const FieldRef& f) {
            if(f.pointer_offset) { if(*f.pointer_offset+8>c->array_stride) throw std::invalid_argument("Field pointer exceeds record stride"); }
            else if(f.offset+field_size(f.type)>c->array_stride) throw std::invalid_argument("Field exceeds record stride");
        };
        fits(c->position); if(c->health) fits(*c->health);
    }
    p.chained=std::move(c);
}
inline Profile parse_profile(const Json& j) {
    if(j.at("schema_version")!=1) throw std::invalid_argument("Unsupported profile schema/adapter");
    const auto adapter=j.at("adapter").get<std::string>();
    if(adapter!="flat-records-v1"&&adapter!="flat-records-v2"&&adapter!="chained-records-v1")
        throw std::invalid_argument("Unsupported profile schema/adapter");
    Profile p; p.adapter=adapter;
    p.process=j.at("process").get<std::string>(); p.module=j.at("module").get<std::string>();
    p.build=j.at("build").get<std::string>(); p.source=j.at("source").get<std::string>();
    p.ready=j.at("ready").get<bool>(); p.fixture=j.value("fixture",false);
    p.head_height=j.at("coordinates").at("head_height").get<double>();
    const auto count=number(j.at("limits").at("max_entities"));
    if(p.process.empty()||p.module.empty()||p.build.empty()||p.source.empty()) throw std::invalid_argument("Missing identity/provenance");
    if(count==0||count>4096) throw std::invalid_argument("max_entities must be 1..4096");
    p.max_entities=static_cast<unsigned>(count);
    if(!std::isfinite(p.head_height)||p.head_height<=0||p.head_height>10000) throw std::invalid_argument("Invalid head height");
    if(adapter=="chained-records-v1") { parse_chained(j,p); return p; }
    p.root_rva=number(j.at("globals").at("root_pointer_rva"));
    const auto& m=j.at("members");
    p.array_data=number(m.at("root.array_data")); p.array_count=number(m.at("root.array_count")); p.matrix=number(m.at("root.view_projection"));
    p.stride=number(m.at("record.stride")); p.position=number(m.at("record.position_f64x3")); p.health=number(m.at("record.health_f32"));
    if(p.stride<24||p.stride>4096||p.position>p.stride-24||p.health>p.stride-4||p.stride*count>1048576)
        throw std::invalid_argument("Invalid record layout or read limit");
    if(p.adapter=="flat-records-v2") {
        if(j.at("skeleton").at("layout")!="goji-humanoid14-world-f64-v1") throw std::invalid_argument("Unsupported skeleton layout");
        p.bones=number(m.at("record.bones_f64x3"));
        const auto bytes=bone_parents.size()*sizeof(Vec3);
        if(p.stride<bytes || *p.bones>p.stride-bytes) throw std::invalid_argument("Skeleton exceeds record stride");
    }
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

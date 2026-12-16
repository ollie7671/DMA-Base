#pragma once
#include "baseline/games/profile.hpp"
#include "baseline/core/camera.hpp"

namespace baseline {
// Profile-driven adapter for pointer-chain layouts such as a global world object
// holding an actor pointer array with optional root-component indirection.
// It performs only read-only batched reads on the acquisition thread.
class ChainedRecordAdapter final : public GameAdapter {
    Profile profile_;
    std::uint64_t generation_{1},sequence_{};
    static bool follow_add(Address base,std::uint64_t offset,std::uint64_t size,Address& out) {
        constexpr Address limit=0x800000000000ULL;
        if(base>=limit||offset>=limit-base) return false;
        out=base+offset;
        return valid_span(out,size);
    }
    Address resolve(Backend& backend,Address base,const ChainRoot& root,Phase phase) const {
        std::vector<Read> reads{{add(base,root.root_rva),8}};
        backend.read_many(reads,phase);
        if(!reads[0].ok()) throw std::runtime_error("Root pointer read failed");
        Address object=reads[0].value<Address>();
        if(!valid_span(object,1)) throw std::runtime_error("Null/invalid root pointer");
        for(auto hop:root.hops) {
            Address address{};
            if(!follow_add(object,hop,8,address)) throw std::runtime_error("Invalid pointer hop address");
            std::vector<Read> next{{address,8}};
            backend.read_many(next,phase);
            if(!next[0].ok()) throw std::runtime_error("Pointer hop read failed");
            object=next[0].value<Address>();
            if(!valid_span(object,1)) throw std::runtime_error("Null/invalid pointer in chain");
        }
        return object;
    }
    static Vec3 decode_vec3(const Read& r,FieldType type) {
        if(type==FieldType::Vec3F32) { std::array<float,3> v{}; std::memcpy(v.data(),r.data.data(),12); return {v[0],v[1],v[2]}; }
        std::array<double,3> v{}; std::memcpy(v.data(),r.data.data(),24); return {v[0],v[1],v[2]};
    }
    static float decode_scalar(const Read& r,FieldType type) {
        if(type==FieldType::F32) return r.value<float>();
        return static_cast<float>(r.value<double>());
    }
public:
    explicit ChainedRecordAdapter(Profile p):profile_(std::move(p)) {
        if(!profile_.chained) throw std::invalid_argument("chained-records-v1 profile data is missing");
    }
    void reset(std::uint64_t g) override { generation_=g; sequence_=0; }
    Snapshot sample(Backend& backend,Address base) override {
        const auto started=std::chrono::steady_clock::now();
        Snapshot s; s.process_connected=true; s.generation=generation_; s.sequence=++sequence_;
        try {
            if(!profile_.ready) throw std::runtime_error("Profile is a template; populate and validate it first");
            const auto& c=*profile_.chained;

            // Camera: resolve the pointer chain every sample, then read view/projection.
            const Address camera_object=resolve(backend,base,c.camera,Phase::Camera);
            CameraMatrices camera;
            if(c.projection_offset==c.view_offset+64) {
                std::vector<Read> reads{{add(camera_object,c.view_offset),128}};
                backend.read_many(reads,Phase::Camera);
                if(!reads[0].ok()) throw std::runtime_error("Camera matrices unreadable");
                camera=decode_camera_matrices(reads[0].data.data(),reads[0].data.size());
            } else {
                std::vector<Read> reads{{add(camera_object,c.view_offset),64},{add(camera_object,c.projection_offset),64}};
                backend.read_many(reads,Phase::Camera);
                if(!reads[0].ok()||!reads[1].ok()) throw std::runtime_error("Camera matrices unreadable");
                std::array<std::uint8_t,128> bytes{};
                std::memcpy(bytes.data(),reads[0].data.data(),64);
                std::memcpy(bytes.data()+64,reads[1].data.data(),64);
                camera=decode_camera_matrices(bytes.data(),bytes.size());
            }
            s.view_projection=column_view_projection(camera);

            // Entity source: world chain -> array header -> entries.
            const Address world_object=resolve(backend,base,c.world,Phase::Discovery);
            std::vector<Read> header{{add(world_object,c.array_data),8},{add(world_object,c.array_count),4}};
            backend.read_many(header,Phase::Discovery);
            if(!header[0].ok()||!header[1].ok()) throw std::runtime_error("Entity array header unreadable");
            const Address data=header[0].value<Address>();
            const auto count=header[1].value<std::int32_t>();
            if(count<0||static_cast<unsigned>(count)>c.max_scan)
                throw std::runtime_error("Entity count exceeds profile max_scan; no silent truncation");

            bool capped=false;
            if(count>0) {
                const auto bytes=static_cast<std::uint64_t>(count)*c.array_stride;
                if(!valid_span(data,bytes)) throw std::runtime_error("Entity array unavailable");
                std::vector<Address> actors;
                if(c.array_pointers) {
                    std::vector<Read> array{{data,static_cast<std::uint32_t>(bytes)}};
                    backend.read_many(array,Phase::Discovery);
                    if(!array[0].ok()) throw std::runtime_error("Entity pointer array unreadable");
                    for(int i=0;i<count;++i) {
                        Address actor{};
                        std::memcpy(&actor,array[0].data.data()+static_cast<std::size_t>(i)*c.array_stride,8);
                        if(valid_span(actor,1)) actors.push_back(actor);
                    }
                } else {
                    for(int i=0;i<count;++i) actors.push_back(data+static_cast<std::uint64_t>(i)*c.array_stride);
                }

                // Optional component pointer for position (e.g. AActor -> RootComponent).
                std::vector<Address> position_bases(actors.size(),0);
                if(c.position.pointer_offset) {
                    std::vector<Read> ptr_reads; std::vector<std::size_t> ptr_index;
                    ptr_reads.reserve(actors.size()); ptr_index.reserve(actors.size());
                    for(std::size_t i=0;i<actors.size();++i) {
                        Address a{};
                        if(!follow_add(actors[i],*c.position.pointer_offset,8,a)) continue;
                        ptr_reads.emplace_back(a,8); ptr_index.push_back(i);
                    }
                    if(!ptr_reads.empty()) backend.read_many(ptr_reads,Phase::Position);
                    for(std::size_t k=0;k<ptr_reads.size();++k) if(ptr_reads[k].ok()) {
                        const auto component=ptr_reads[k].value<Address>();
                        if(valid_span(component,1)) position_bases[ptr_index[k]]=component;
                    }
                } else {
                    for(std::size_t i=0;i<actors.size();++i) position_bases[i]=actors[i];
                }

                // Read positions for every resolved actor in one batch.
                const auto psize=field_size(c.position.type);
                std::vector<Read> pos_reads; std::vector<std::size_t> pos_index;
                pos_reads.reserve(actors.size()); pos_index.reserve(actors.size());
                for(std::size_t i=0;i<actors.size();++i) {
                    if(!position_bases[i]) continue;
                    Address a{};
                    if(!follow_add(position_bases[i],c.position.offset,psize,a)) continue;
                    pos_reads.emplace_back(a,static_cast<std::uint32_t>(psize)); pos_index.push_back(i);
                }
                if(!pos_reads.empty()) backend.read_many(pos_reads,Phase::Position);

                struct Pending { Address actor{},base{}; Vec3 feet{}; };
                std::vector<Pending> pending;
                for(std::size_t k=0;k<pos_reads.size();++k) {
                    if(!pos_reads[k].ok()) continue;
                    const Vec3 feet=decode_vec3(pos_reads[k],c.position.type);
                    if(!finite(feet)) continue;
                    if(pending.size()>=profile_.max_entities) { capped=true; break; }
                    const auto i=pos_index[k];
                    pending.push_back({actors[i],position_bases[i],feet});
                }

                // Optional health field, direct or through a component pointer.
                std::vector<float> health(pending.size(),100.f);
                if(c.health) {
                    const auto& h=*c.health;
                    const auto hsize=field_size(h.type);
                    std::vector<Address> health_bases(pending.size(),0);
                    if(!h.pointer_offset) {
                        for(std::size_t i=0;i<pending.size();++i) health_bases[i]=pending[i].actor;
                    } else if(c.position.pointer_offset&&*c.position.pointer_offset==*h.pointer_offset) {
                        for(std::size_t i=0;i<pending.size();++i) health_bases[i]=pending[i].base;
                    } else {
                        std::vector<Read> ptr_reads; std::vector<std::size_t> ptr_index;
                        for(std::size_t i=0;i<pending.size();++i) {
                            Address a{};
                            if(!follow_add(pending[i].actor,*h.pointer_offset,8,a)) continue;
                            ptr_reads.emplace_back(a,8); ptr_index.push_back(i);
                        }
                        if(!ptr_reads.empty()) backend.read_many(ptr_reads,Phase::Details);
                        for(std::size_t k=0;k<ptr_reads.size();++k) if(ptr_reads[k].ok()) {
                            const auto component=ptr_reads[k].value<Address>();
                            if(valid_span(component,1)) health_bases[ptr_index[k]]=component;
                        }
                    }
                    std::vector<Read> hreads; std::vector<std::size_t> hindex;
                    for(std::size_t i=0;i<pending.size();++i) {
                        if(!health_bases[i]) continue;
                        Address a{};
                        if(!follow_add(health_bases[i],h.offset,hsize,a)) continue;
                        hreads.emplace_back(a,static_cast<std::uint32_t>(hsize)); hindex.push_back(i);
                    }
                    if(!hreads.empty()) backend.read_many(hreads,Phase::Details);
                    for(std::size_t k=0;k<hreads.size();++k) if(hreads[k].ok()) {
                        const float value=decode_scalar(hreads[k],h.type);
                        if(std::isfinite(value)) health[hindex[k]]=value;
                    }
                }
                for(std::size_t i=0;i<pending.size();++i) {
                    Entity e; e.id=pending[i].actor; e.feet=pending[i].feet; e.head=e.feet; e.head.z+=profile_.head_height;
                    e.health=health[i]; e.label="Entity "+std::to_string(i); s.entities.push_back(std::move(e));
                }
            }
            s.world_ready=true; s.status=profile_.adapter;
            if(capped) s.status+=" | capped at max_entities";
        } catch(const std::exception& e) { s.entities.clear(); s.status=e.what(); }
        s.telemetry=backend.telemetry(); s.captured=std::chrono::steady_clock::now();
        s.sample_ms=std::chrono::duration<double,std::milli>(s.captured-started).count(); return s;
    }
};
}

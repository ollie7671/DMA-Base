#pragma once
#include "baseline/games/profile.hpp"
#include <map>

namespace baseline {
// In-memory driver used by demos and tests. No DMA hardware is touched.
class FixtureDriver final : public ScatterDriver {
    std::map<Address,std::uint8_t> bytes_;
    std::vector<Read*> pending_;
    bool opened_{};
public:
    unsigned opens{},closes{},clears{},executions{};
    bool fail_open{},fail_execute{},fail_clear{};
    Address fail_prepare_at{};
    template<class T> void put(Address a,const T& value) {
        const auto* p=reinterpret_cast<const std::uint8_t*>(&value);
        for(std::size_t i=0;i<sizeof(T);++i) bytes_[a+i]=p[i];
    }
    bool open() noexcept override { if(fail_open) return false; opened_=true; ++opens; return true; }
    bool prepare(Read& r) noexcept override {
        if(!opened_||r.address==fail_prepare_at) return false;
        try { pending_.push_back(&r); return true; } catch(...) { return false; }
    }
    bool execute() noexcept override {
        ++executions;
        for(auto* r:pending_) {
            r->received=0;
            for(std::uint32_t i=0;i<r->size;++i) {
                auto found=bytes_.find(r->address+i); if(found==bytes_.end()) break;
                r->data[i]=found->second; ++r->received;
            }
        }
        return !fail_execute;
    }
    bool clear() noexcept override { ++clears; if(fail_clear) return false; pending_.clear(); return true; }
    void close() noexcept override { if(opened_) ++closes; opened_=false; pending_.clear(); }
};
inline void seed_demo(FixtureDriver& d,double time=0) {
    d.put<Address>(0x100100,0x200000);
    d.put<Address>(0x200000,0x300000); d.put<std::int32_t>(0x200008,3);
    Matrix m; m.m={0.10f,0,0,0, 0,0,0.25f,-0.3f, 0,0.1f,0,0, 0,0,0,1};
    d.put(0x200020,m);
    for(int i=0;i<3;++i) {
        const Address a=0x300000+i*32;
        d.put(a,Vec3{(i-1)*4.0+std::sin(time+i),10,0});
        d.put<float>(a+24,100.f-i*20.f); d.put<std::uint32_t>(a+28,0);
    }
}
}

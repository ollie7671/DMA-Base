#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

namespace baseline {
using Address = std::uint64_t;
#ifdef _WIN32
using ReadCount = unsigned long; // DWORD, including its exact pointer type.
#else
using ReadCount = std::uint32_t;
#endif
static_assert(sizeof(ReadCount) == 4);
enum class Phase : unsigned { Discovery, Position, Details, Camera, Diagnostics, Count };
struct Read {
    Address address{};
    std::uint32_t size{};
    std::vector<std::uint8_t> data;
    ReadCount received{};
    bool prepared{};
    Read(Address a,std::uint32_t n):address(a),size(n) {}
    bool ok() const { return prepared && received == size && size != 0; }
    template<class T> T value() const {
        if (!ok() || sizeof(T) != size) throw std::runtime_error("Incomplete or incorrectly sized read");
        T result{}; std::memcpy(&result, data.data(), sizeof(T)); return result;
    }
};
inline bool valid_span(Address a, std::uint64_t n) {
    constexpr Address limit = 0x800000000000ULL;
    return a >= 0x10000 && a < limit && n > 0 && n <= 1048576 && n <= limit-a;
}
struct Counters {
    std::uint64_t batches{}, prepared{}, failed{}, requested_bytes{}, received_bytes{};
    double prepare_ms{}, execute_ms{}, clear_ms{};
};
struct Telemetry {
    std::array<Counters, static_cast<unsigned>(Phase::Count)> phases{};
    std::uint64_t handles_opened{}, handles_closed{}, clear_failures{};
};
// Single acquisition thread owns a driver and backend. All operations are reads.
// Buffers and counts passed to prepare remain alive until clear/close.
class ScatterDriver {
public:
    virtual ~ScatterDriver() = default;
    virtual bool open() noexcept = 0;
    virtual bool prepare(Read&) noexcept = 0;
    virtual bool execute() noexcept = 0;
    virtual bool clear() noexcept = 0;
    virtual void close() noexcept = 0;
};
class Backend {
    std::unique_ptr<ScatterDriver> driver_;
    bool open_{};
    Telemetry stats_;
    using Clock = std::chrono::steady_clock;
    static double ms(Clock::time_point a, Clock::time_point b) {
        return std::chrono::duration<double,std::milli>(b-a).count();
    }
    void close() noexcept {
        if (open_) { driver_->close(); open_=false; ++stats_.handles_closed; }
    }
public:
    explicit Backend(std::unique_ptr<ScatterDriver> d) : driver_(std::move(d)) {
        if (!driver_) throw std::invalid_argument("Missing memory driver");
    }
    Backend(const Backend&)=delete;
    Backend& operator=(const Backend&)=delete;
    ~Backend() { close(); }
    const Telemetry& telemetry() const { return stats_; }
    void read_many(std::vector<Read>& reads, Phase phase) {
        auto index=static_cast<unsigned>(phase);
        if (index >= stats_.phases.size()) throw std::invalid_argument("Invalid phase");
        if (reads.size()>4096) throw std::invalid_argument("Batch exceeds 4096 ranges");
        std::uint64_t total=0;
        for (const auto& r:reads) total+=r.size;
        if (total>16*1024*1024) throw std::invalid_argument("Batch exceeds 16 MiB");
        // Allocate first: no allocation exceptions after SDK retains pointers.
        for(auto& r:reads) { r.received=0; r.prepared=false; r.data.assign(valid_span(r.address,r.size)?r.size:0,0); }
        if(reads.empty()) return;
        auto& c=stats_.phases[index]; ++c.batches; c.requested_bytes+=total;
        if(!open_) {
            open_=driver_->open();
            if(!open_) { c.failed+=reads.size(); return; }
            ++stats_.handles_opened;
        }
        const auto start=Clock::now();
        std::size_t prepared=0;
        for(auto& r:reads) if(!r.data.empty()) {
            r.prepared=driver_->prepare(r);
            if(r.prepared) { ++prepared; ++c.prepared; }
        }
        const auto ready=Clock::now();
        const bool executed=prepared && driver_->execute();
        const auto done=Clock::now();
        // Clear while caller-owned buffers are still alive; close on failure.
        if(!driver_->clear()) { ++stats_.clear_failures; close(); }
        const auto cleared=Clock::now();
        c.prepare_ms+=ms(start,ready); c.execute_ms+=ms(ready,done); c.clear_ms+=ms(done,cleared);
        for(auto& r:reads) {
            if(!executed || !r.prepared || r.received>r.size) r.received=0;
            c.received_bytes+=r.received;
            if(!r.ok()) { ++c.failed; std::fill(r.data.begin(),r.data.end(),0); }
        }
    }
};
}

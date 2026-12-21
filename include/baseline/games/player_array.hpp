#pragma once
// Marathon 249798 player array (read-only fast path; verified live 2026-12-18 night against
// Marathon.exe PID 21520, module base 0x7FF72D360000):
//   module + 0x34F047C8 -> pointer to 32 slots x 0x370 bytes
//   slot + 0x310  float4 plain position: only the local player's slot carries (x,y,z,1)
//   slot + 0x100  float4 position encrypted: both qwords XOR the slot key
//   slot + 0x124  uint32 RVA (module-relative) of a tiny key stub -> 64-bit XOR key
//   slot + 0x120  uint32 actor / team id
//   module + 0x369A9560 float4 local (camera) position
// Slots whose key decrypts to (0,0,0,1) are empty/stale. The key stubs are heavily obfuscated
// (short jumps over junk bytes, trampolines returning the next stub), so they are evaluated with
// Unicorn (unicorn.dll loaded dynamically, x86-64, read-only memory hook through the acquisition
// Backend) and cached per RVA. Everything here is read-only and runs on the acquisition worker.
#include "baseline/core/memory.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace baseline::player_array {
inline constexpr std::uint64_t rva_player_list = 0x34F047C8ULL;
inline constexpr std::uint64_t rva_local_pos = 0x369A9560ULL;
inline constexpr std::uint64_t rva_view_matrix = 0x3526EF50ULL;
inline constexpr std::uint32_t stride = 0x370, slots = 32;
inline constexpr std::uint32_t off_enc = 0x100, off_key_rva = 0x124, off_team = 0x130, off_plain = 0x310; // +0x130 = team id (live: teammates share it); +0x134 = squad/secondary id
inline constexpr std::uint64_t max_key_rva = 0x24000000ULL; // module image span holding the key stubs

struct Slot {
    int index = -1;
    bool local = false;
    std::uint32_t team = 0;
    float pos[3]{};
    // Body points decoded from the other encrypted float4 blocks of the 16-byte-block + key-stub
    // pattern (block at +B, key stub RVA at +B+0x24): torso (~root+1.15), head (~root+1.5),
    // top (~root+1.53). Observed in snap9: +0x140 torso, +0x170 head, +0x1A0 top (+0x1E0 repeats
    // head); +0x220/+0x250/+0x280 decode to (0,0,0,1) when unused.
    float torso[3]{}, head[3]{}, top[3]{};
    bool has_torso = false, has_head = false, has_top = false;
};

inline bool plausible(const float v[3]) {
    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) return false;
    if (std::fabs(v[0]) > 4000.f || std::fabs(v[1]) > 4000.f || std::fabs(v[2]) > 4000.f) return false;
    return (std::fabs(v[0]) + std::fabs(v[1]) + std::fabs(v[2])) > 1.f;
}

// enc16 = slot + 0x100 (16 bytes) XOR key (both qwords) -> first three floats.
inline bool decrypt(const std::uint8_t *enc16, std::uint64_t key, float out[3]) {
    if (!key) return false;
    std::uint64_t raw[2];
    std::memcpy(raw, enc16, 16);
    raw[0] ^= key;
    raw[1] ^= key;
    float v[4];
    std::memcpy(v, raw, 16);
    if (!plausible(v)) return false;
    out[0] = v[0];
    out[1] = v[1];
    out[2] = v[2];
    return true;
}

// Evaluate the key stub at `func_addr` with Unicorn. Returns the 64-bit key (RAX at return), 0 on failure.
class KeyEval {
#ifdef _WIN32
    using uc_engine = void *;
    using uc_hook = std::size_t;
    using uc_err = int;
    using fn_open = uc_err(__cdecl *)(int, int, uc_engine *);
    using fn_close = uc_err(__cdecl *)(uc_engine);
    using fn_mem_map = uc_err(__cdecl *)(uc_engine, std::uint64_t, std::size_t, std::uint32_t);
    using fn_mem_write = uc_err(__cdecl *)(uc_engine, std::uint64_t, const void *, std::size_t);
    using fn_reg_write = uc_err(__cdecl *)(uc_engine, int, const void *);
    using fn_reg_read = uc_err(__cdecl *)(uc_engine, int, void *);
    using fn_hook_add = uc_err(__cdecl *)(uc_engine, uc_hook *, int, void *, void *, std::uint64_t, std::uint64_t);
    using fn_emu_start = uc_err(__cdecl *)(uc_engine, std::uint64_t, std::uint64_t, std::uint64_t, std::size_t);
    using fn_emu_stop = uc_err(__cdecl *)(uc_engine);
    HMODULE module_{};
    fn_open open_{};
    fn_close close_{};
    fn_mem_map mem_map_{};
    fn_mem_write mem_write_{};
    fn_reg_write reg_write_{};
    fn_reg_read reg_read_{};
    fn_hook_add hook_add_{};
    fn_emu_start emu_start_{};
    fn_emu_stop emu_stop_{};
#endif
    bool tried_{false}, ok_{false};
    Backend *backend_{};
    std::uint64_t lo_{}, hi_{};
    int stops_{};

    void load() {
        if (tried_) return;
        tried_ = true;
#ifdef _WIN32
        module_ = LoadLibraryA("unicorn.dll");
        if (!module_) module_ = LoadLibraryA("libunicorn.dll");
        if (!module_) return;
        open_ = reinterpret_cast<fn_open>(GetProcAddress(module_, "uc_open"));
        close_ = reinterpret_cast<fn_close>(GetProcAddress(module_, "uc_close"));
        mem_map_ = reinterpret_cast<fn_mem_map>(GetProcAddress(module_, "uc_mem_map"));
        mem_write_ = reinterpret_cast<fn_mem_write>(GetProcAddress(module_, "uc_mem_write"));
        reg_write_ = reinterpret_cast<fn_reg_write>(GetProcAddress(module_, "uc_reg_write"));
        reg_read_ = reinterpret_cast<fn_reg_read>(GetProcAddress(module_, "uc_reg_read"));
        hook_add_ = reinterpret_cast<fn_hook_add>(GetProcAddress(module_, "uc_hook_add"));
        emu_start_ = reinterpret_cast<fn_emu_start>(GetProcAddress(module_, "uc_emu_start"));
        emu_stop_ = reinterpret_cast<fn_emu_stop>(GetProcAddress(module_, "uc_emu_stop"));
        ok_ = open_ && close_ && mem_map_ && mem_write_ && reg_write_ && reg_read_ && hook_add_ && emu_start_ && emu_stop_;
#endif
    }

public:
    bool available() {
        load();
        return ok_;
    }

#ifdef _WIN32
    static bool __cdecl mem_hook(uc_engine uc, int, std::uint64_t addr, int, std::int64_t, void *user) {
        auto *self = static_cast<KeyEval *>(user);
        if (!self || !self->ok_) return false;
        const std::uint64_t page = addr & ~0xFFFULL;
        self->mem_map_(uc, page, 0x1000, 7); // already-mapped pages return an error; ignore
        std::vector<Read> r;
        r.emplace_back(page, 0x1000u);
        bool got = false;
        try {
            self->backend_->read_many(r, Phase::Diagnostics);
            got = r[0].ok();
        } catch (...) {
            got = false;
        }
        if (got) self->mem_write_(uc, page, r[0].data.data(), 0x1000);
        return true;
    }
    static void __cdecl code_hook(uc_engine uc, std::uint64_t addr, std::uint32_t, void *user) {
        auto *self = static_cast<KeyEval *>(user);
        if (!self) return;
        if (addr >= self->lo_ && addr < self->hi_) return;
        ++self->stops_;
        self->emu_stop_(uc);
    }
#endif

    std::uint64_t evaluate(Backend &backend, Address module_base, std::uint64_t func_addr,
                           std::uint64_t module_span = max_key_rva) {
        load();
        if (!ok_) return 0;
#ifdef _WIN32
        if (!func_addr || func_addr < module_base || func_addr >= module_base + module_span) return 0;
        uc_engine uc = nullptr;
        if (open_(4 /*UC_ARCH_X86*/, 8 /*UC_MODE_64*/, &uc) != 0 || !uc) return 0;
        backend_ = &backend;
        lo_ = module_base;
        hi_ = module_base + module_span;
        stops_ = 0;
        constexpr std::uint64_t stack_base = 0x7FFE0000ULL, stack_size = 0x10000ULL, stop_addr = 0xDEAD0000ULL;
        std::uint64_t result = 0;
        bool ran = false;
        do {
            if (mem_map_(uc, stack_base, stack_size, 7) != 0) break;
            const std::uint64_t rsp = stack_base + stack_size - 0x100;
            if (mem_map_(uc, stop_addr & ~0xFFFULL, 0x1000, 7) != 0) break;
            if (mem_write_(uc, rsp, &stop_addr, 8) != 0) break;
            const std::uint64_t zero = 0;
            for (int reg : {35 /*RAX*/, 38 /*RCX*/, 40 /*RDX*/, 106 /*R8*/, 107 /*R9*/}) reg_write_(uc, reg, &zero);
            reg_write_(uc, 44 /*RSP*/, &rsp);
            reg_write_(uc, 36 /*RBP*/, &rsp);
            uc_hook hk_mem = 0, hk_code = 0;
            hook_add_(uc, &hk_mem, (1 << 4) | (1 << 5) | (1 << 6), reinterpret_cast<void *>(&mem_hook), this, 1, 0);
            hook_add_(uc, &hk_code, (1 << 3), reinterpret_cast<void *>(&code_hook), this, 1, 0);
            const uc_err err = emu_start_(uc, func_addr, stop_addr, 0, 20000);
            reg_read_(uc, 35 /*RAX*/, &result);
            ran = err == 0 || stops_ > 0;
        } while (false);
        close_(uc);
        backend_ = nullptr;
        return ran ? result : 0;
#else
        (void)backend;
        (void)module_base;
        (void)func_addr;
        (void)module_span;
        return 0;
#endif
    }
};

// State carried by the feed: cached keys + last successful array read.
struct State {
    KeyEval eval;
    std::unordered_map<std::uint32_t, std::uint64_t> keys; // rva -> key (0 = evaluated, failed)
    std::vector<Slot> players;                             // valid players of the last tick (local flagged)
    std::uint64_t reads = 0, read_fail = 0, evals = 0;
    std::uint64_t list_ptr = 0;                            // cached player-list pointer (one read/tick steady state)
    float local_pos[3]{};
    bool have_local = false;
    double last_ms = 0;                                    // duration of the last read_slots call
    std::vector<std::uint8_t> raw;                         // copy of the last 32 x 0x370 slot table (for the probes)
};

// One tick: read the local position, the array pointer and the 32 slots (one read), decrypt the
// valid slots. Complex keys are evaluated once per RVA (cached in `st.keys`).
inline void read_slots(Backend &backend, Address module_base, State &st) {
    const auto t0 = std::chrono::steady_clock::now();
    struct Timer {
        State &s;
        std::chrono::steady_clock::time_point t;
        ~Timer() { s.last_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
    } timer{st, t0};
    st.players.clear();
    st.have_local = false;
    auto read = [&](Address addr, std::uint32_t size, Read &out) {
        std::vector<Read> r;
        r.emplace_back(addr, size);
        try {
            backend.read_many(r, Phase::Position);
        } catch (...) {
            return false;
        }
        if (!r[0].ok()) return false;
        out = std::move(r[0]);
        return true;
    };
    ++st.reads;
    auto apply_local = [&](const Read &lp) {
        if (!lp.ok()) return;
        float v[4];
        std::memcpy(v, lp.data.data(), 16);
        if (plausible(v)) {
            st.local_pos[0] = v[0];
            st.local_pos[1] = v[1];
            st.local_pos[2] = v[2];
            st.have_local = true;
        }
    };
    // Steady state: one batched read (local position + 32 slots). The list pointer is cached; only
    // when the array read fails (list reallocated) is the pointer re-read.
    Read lp(0, 16), blob(0, stride * slots);
    if (st.list_ptr) {
        std::vector<Read> r;
        r.emplace_back(module_base + rva_local_pos, 16u);
        r.emplace_back(st.list_ptr, stride * slots);
        bool ok = false;
        try {
            backend.read_many(r, Phase::Position);
            ok = r[1].ok();
        } catch (...) {
            ok = false;
        }
        if (ok) {
            lp = std::move(r[0]);
            blob = std::move(r[1]);
            apply_local(lp);
        } else {
            st.list_ptr = 0; // list moved: re-resolve the pointer below (this tick falls back to the skeleton feed)
        }
    }
    if (!st.list_ptr) {
        Read ptr_read(0, 8);
        if (!read(module_base + rva_player_list, 8, ptr_read)) {
            ++st.read_fail;
            return;
        }
        const std::uint64_t list = ptr_read.value<std::uint64_t>();
        if (list < 0x10000 || list >= 0x800000000000ULL) {
            ++st.read_fail;
            return;
        }
        st.list_ptr = list;
        if (!read(list, stride * slots, blob)) {
            st.list_ptr = 0;
            ++st.read_fail;
            return;
        }
        if (read(module_base + rva_local_pos, 16, lp)) apply_local(lp);
    }
    const std::uint8_t *b = blob.data.data();
    st.raw.assign(b, b + stride * slots);
    // Decode the extra body-point blocks (torso/head/top) of a slot: block at +boff, key stub RVA
    // at +boff+0x24, 16-byte XOR with the key; origin blocks decode to (0,0,0,1) and are ignored.
    auto decode_point = [&](const std::uint8_t *slot, std::uint32_t boff, float out[3]) -> bool {
        if (boff + 0x28 > stride) return false;
        std::uint32_t rva = 0;
        std::memcpy(&rva, slot + boff + 0x24, 4);
        if (rva < 0x1000u || rva >= max_key_rva) return false;
        std::uint64_t key = 0;
        auto it = st.keys.find(rva);
        if (it != st.keys.end()) {
            key = it->second;
        } else {
            key = st.eval.evaluate(backend, module_base, module_base + rva);
            ++st.evals;
            st.keys[rva] = key;
        }
        if (!key) return false;
        float v[3];
        if (!decrypt(slot + boff, key, v)) return false;
        out[0] = v[0];
        out[1] = v[1];
        out[2] = v[2];
        return true;
    };
    for (std::uint32_t i = 0; i < slots; ++i) {
        const std::uint8_t *slot = b + static_cast<std::size_t>(i) * stride;
        float plain[4];
        std::memcpy(plain, slot + off_plain, 16);
        std::uint32_t team = 0;
        std::memcpy(&team, slot + off_team, 4);
        if (plain[3] == 1.0f && plausible(plain)) {
            // Plain slot = the local player.
            Slot s;
            s.index = static_cast<int>(i);
            s.local = true;
            s.team = team;
            std::memcpy(s.pos, plain, 12);
            s.has_torso = decode_point(slot, 0x140, s.torso);
            s.has_head = decode_point(slot, 0x170, s.head);
            s.has_top = decode_point(slot, 0x1A0, s.top);
            st.players.push_back(s);
            continue;
        }
        std::uint32_t rva = 0;
        std::memcpy(&rva, slot + off_key_rva, 4);
        if (rva < 0x1000u || rva >= max_key_rva) continue;
        auto it = st.keys.find(rva);
        std::uint64_t key = 0;
        if (it != st.keys.end()) {
            key = it->second;
        } else {
            key = st.eval.evaluate(backend, module_base, module_base + rva);
            ++st.evals;
            st.keys[rva] = key;
        }
        if (!key) continue;
        float pos[3];
        if (!decrypt(slot + off_enc, key, pos)) continue;
        // The local player also has an encrypted copy: skip anything at the local ground point.
        if (st.have_local) {
            const float dx = pos[0] - st.local_pos[0], dy = pos[1] - st.local_pos[1];
            if (std::fabs(dx) < 0.3f && std::fabs(dy) < 0.3f && std::fabs(pos[2] - st.local_pos[2]) < 0.8f) continue;
        }
        bool dup = false;
        for (const auto &p : st.players) {
            if (p.local) continue;
            const float dx = p.pos[0] - pos[0], dy = p.pos[1] - pos[1], dz = p.pos[2] - pos[2];
            if (dx * dx + dy * dy + dz * dz < 0.36f) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        Slot s;
        s.index = static_cast<int>(i);
        s.team = team;
        std::memcpy(s.pos, pos, 12);
        s.has_torso = decode_point(slot, 0x140, s.torso);
        s.has_head = decode_point(slot, 0x170, s.head);
        s.has_top = decode_point(slot, 0x1A0, s.top);
        st.players.push_back(s);
    }
}
} // namespace baseline::player_array

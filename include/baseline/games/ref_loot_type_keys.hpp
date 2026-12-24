#pragma once
// Loot "type key" table - harvested live from ref's own /loot output (2026-12-23, matches #1/#2).
//
// Why: ref's /loot name comes from a per-instance `type_hash` that is NOT stored in the 0x150
// master record (verified across 119+ live rows, every byte offset).  What IS readable for a
// loot handle is its descriptor slot: desc = (handle >> 13) & 0x3FF, index = handle & 0x1FFF,
// 0x20-byte stride - dword0 of that row is `0xC000xxxx` and is constant per ref type_hash
// (119 live rows: type_hash -> key is a function, never two keys for one type_hash).
// For containers (pool kinds 5/9/13) the key mapped 1:1 to ref's name in every sample, so the
// key gives exact container names without ref.  Item keys are coarser (one key can cover several
// item names, e.g. 0xC00040C4 -> Advanced Shield Charge / Patch Kit / Inferior Patch Kit /
// Shield Charge); only keys that were unambiguous across all live samples are listed here, the
// rest fall back to the record-word heuristics in item::classify.
//
// Values (name/category/tier/is_item/pool_kind) are ref's own /loot fields for that key.
// UPDATED 2026-12-23 live session 4 (same game process, 640-row /loot sample) - keys are FRAGILE
// family labels: with the larger sample four previous single-name keys turned out to span more
// names (0xC0004054 Signal Jammer -> +Anti-Virus Pack, 0xC000408C Advanced Ammo Crate -> Ammo/
// Enhanced Ammo Crate, 0xC0004744 Overrun AR -> +Longshot, 0xC0004C84 Retaliator LMG -> +Demolition
// HMG) and were demoted to hints.  rows[] is the union (across sessions) of keys whose observed
// names only ever agreed; anything still ambiguous gets a category hint only.  Treat rows[] as
// best-effort: a name can still be one member of an unseen family.
#include <cstdint>

namespace baseline::skeleton::item::typekey {

struct Row {
    std::uint32_t key;      // desc-slot dword0 (0xC000xxxx)
    const char *name;       // exact ref /loot name
    std::uint8_t category;  // ref /loot "category"
    std::uint8_t tier;      // ref /loot "tier"
    std::uint8_t is_item;   // ref /loot "is_item"
    std::uint8_t pool_kind; // ref /loot "pool_kind" seen for this key (informational)
};

inline constexpr Row rows[] = {
    {0xC0002E14u, "UESC Cert", 4, 5, 1, 19},
    {0xC0002F94u, "Drinkable Cheeseburger", 2, 2, 1, 19},
    {0xC0002FE4u, "Survey Drone Cartridge", 2, 2, 1, 19},
    {0xC0002FFCu, "Lockbox Key", 4, 1, 1, 19},
    {0xC000338Cu, "Coordinate Datapad", 3, 0, 1, 19},
    {0xC00033F4u, "Tick Nest", 4, 0, 0, 5},
    {0xC0003584u, "8XS Base Pack", 1, 1, 1, 19},
    {0xC0003964u, "Inferior Self-Revive", 3, 0, 1, 19},
    {0xC0003B24u, "Sparkleaf", 3, 1, 1, 19},
    {0xC0003B94u, "Reinforced Shields V1", 1, 1, 1, 19},
    {0xC0003BD4u, "Tarax Seed", 3, 2, 1, 19},
    {0xC0003F14u, "Frost Mine", 3, 1, 1, 19},
    {0xC0003FE4u, "Claymore Mine", 3, 0, 1, 19},
    {0xC00040F4u, "Red Signal Flare", 3, 0, 1, 19},
    {0xC0004784u, "V85 Circuit Breaker", 1, 0, 1, 19},
    {0xC00047A4u, "V11 Punch", 1, 0, 1, 19},
    {0xC0004824u, "V22 Volt Thrower", 1, 0, 1, 19},
    {0xC0004A8Cu, "UESC Drone Salvage", 1, 2, 0, 19},
    {0xC0004B44u, "Spore Sample", 3, 0, 1, 19},
    {0xC0004C84u, "Retaliator LMG", 1, 0, 1, 19},
    {0xC0005014u, "Tick Embryo", 4, 0, 0, 19},
    {0xC0005194u, "UESC Gear", 1, 2, 0, 19},
    {0xC0005C54u, "UESC Field Gear", 1, 2, 0, 19},
    {0xC000653Cu, "Tick Nest", 4, 0, 0, 5},
    {0xC000656Cu, "Tick Nest", 4, 0, 0, 5},
    {0xC000665Cu, "Master Code Post (Red)", 4, 0, 0, 9},
    {0xC0006A9Cu, "Cargo Box", 3, 1, 0, 9},
    {0xC0006D54u, "Abandoned Gear", 2, 4, 0, 19},
    {0xC0007544u, "Core Storage", 4, 0, 0, 9},
    {0xC00075A4u, "Fire Equipment Cabinet", 4, 0, 0, 9},
    {0xC00075D4u, "Folio", 2, 3, 0, 9},
    {0xC000760Cu, "Folio", 2, 3, 0, 9},
    {0xC0007634u, "Bioprinter", 4, 0, 0, 9},
    {0xC0007664u, "Medical Cabinet", 4, 0, 0, 9},
    {0xC00076A4u, "Munitions Crate", 0, 1, 0, 9},
    {0xC00076B4u, "Arms Cabinet", 1, 2, 0, 9},
    {0xC0007714u, "Tool Cart", 3, 1, 0, 9},
    {0xC0007754u, "Coffer", 2, 3, 0, 9},
    {0xC00077DCu, "High-End Strongbox", 2, 4, 0, 9},
    {0xC0007834u, "Arms Locker", 1, 2, 0, 9},
    {0xC0007844u, "Strongbox", 2, 3, 0, 9},
    {0xC000786Cu, "Foot Locker", 3, 1, 0, 9},
    {0xC0007AC4u, "Pinnacle Strongbox", 2, 5, 0, 9},
    {0xC0007ECCu, "UESC-FB Strongbox", 2, 3, 0, 9},
    {0xC0007F3Cu, "UESC-FB Strongbox", 2, 3, 0, 19},
    {0xC0008264u, "Trunk", 3, 1, 0, 9},
    {0xC00082C4u, "Coffer", 2, 3, 0, 9},
    {0xC0008334u, "Cache Duffel", 2, 3, 0, 9},
    {0xC000837Cu, "UESC Supply Crate", 3, 1, 0, 9},
    {0xC000839Cu, "UESC Supply Crate", 3, 1, 0, 9},
    {0xC0008434u, "Cache Case", 2, 3, 0, 9},
    {0xC0008674u, "Lockbox", 2, 3, 0, 9},
    {0xC00086A4u, "Lockbox", 2, 3, 0, 9},
    {0xC00086E4u, "Folio", 2, 3, 0, 9},
    {0xC0008EF4u, "Wall Safe", 2, 3, 0, 9},
    {0xC0008FDCu, "Trunk", 3, 1, 0, 9},
    {0xC0009CB4u, "Extraction Machine", 4, 0, 0, 9},
    {0xC000ACE4u, "DCON", 4, 0, 0, 9},
    {0xC000DF6Cu, "UESC Crate", 3, 1, 0, 9},
    {0xC000DFCCu, "UESC Drone Salvage", 1, 2, 0, 13},
    {0xC000DFFCu, "UESC Crate", 3, 1, 0, 9},
    {0xC001453Cu, "UESC Gear", 1, 2, 0, 13},
};

inline bool valid_key(std::uint32_t key) { return (key & 0xFFFF0000u) == 0xC0000000u; }

inline const Row *find(std::uint32_t key) {
    if (!valid_key(key)) return nullptr;
    for (const auto &r : rows)
        if (r.key == key) return &r;
    return nullptr;
}

// Ambiguous keys: several item names share one key (ref's type_hash is coarse for these - e.g.
// 0xC00040C4 = Advanced Shield Charge / Patch Kit / Inferior Patch Kit / Shield Charge).
// Only the category is listed, and only when every observed name for that key agreed on it;
// the name stays with the old record-word heuristics / generic "Loot".
struct Hint {
    std::uint32_t key;
    std::uint8_t category;
};
inline constexpr Hint hints[] = {
    {0xC0002E04u, 3},
    {0xC0002E54u, 2},
    {0xC0003094u, 1},
    {0xC0003194u, 3},
    {0xC00031C4u, 3},
    {0xC00032D4u, 1},
    {0xC0003604u, 1},
    {0xC0003944u, 0},
    {0xC0003BBCu, 1},
    {0xC0003F44u, 3},
    {0xC0004044u, 3},
    {0xC0004054u, 3},
    {0xC000408Cu, 3},
    {0xC0004094u, 3},
    {0xC00040C4u, 3},
    {0xC0004744u, 1},
    {0xC0004764u, 1},
    {0xC0008544u, 2},
};

inline const Hint *hint(std::uint32_t key) {
    if (!valid_key(key)) return nullptr;
    for (const auto &h : hints)
        if (h.key == key) return &h;
    return nullptr;
}

} // namespace baseline::skeleton::item::typekey

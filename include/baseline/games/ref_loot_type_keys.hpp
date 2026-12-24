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
    // Containers - unambiguous 1:1 with the ref name.
    {0xC0007844u, "Strongbox", 2, 3, 0, 9},
    {0xC0007754u, "Coffer", 2, 3, 0, 9},
    {0xC00075D4u, "Folio", 2, 3, 0, 9},
    {0xC00077F4u, "Trunk", 3, 1, 0, 9},
    {0xC0007714u, "Tool Cart", 3, 1, 0, 9},
    {0xC00076A4u, "Munitions Crate", 0, 1, 0, 9},
    {0xC0007544u, "Core Storage", 4, 0, 0, 9},
    {0xC0007664u, "Medical Cabinet", 4, 0, 0, 9},
    {0xC00075A4u, "Fire Equipment Cabinet", 4, 0, 0, 9},
    {0xC0007834u, "Arms Locker", 1, 2, 0, 9},
    {0xC000ACE4u, "DCON", 4, 0, 0, 9},
    {0xC000665Cu, "Master Code Post (Red)", 4, 0, 0, 9},
    {0xC000656Cu, "Tick Nest", 4, 0, 0, 5},
    {0xC000DFCCu, "UESC Drone Salvage", 1, 2, 0, 13},
    // Lootable objects / items whose key was consistent across every live sample.
    {0xC0005194u, "UESC Gear", 1, 2, 0, 19},
    {0xC0004B44u, "Spore Sample", 3, 0, 1, 19},
    {0xC0003B24u, "Sparkleaf", 3, 1, 1, 19},
    {0xC0002E04u, "Dynamic Compounds", 3, 1, 1, 19},
    {0xC0002E54u, "Data Card [300 EB]", 2, 2, 1, 19},
    {0xC000338Cu, "Coordinate Datapad", 3, 0, 1, 19},
    {0xC0003584u, "8XS Base Pack", 1, 1, 1, 19},
    {0xC000408Cu, "Advanced Ammo Crate", 3, 2, 1, 19},
    {0xC00047A4u, "V11 Punch", 1, 0, 1, 19},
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
    {0xC0003194u, 3}, // Fractal Circuit / Paradox Circuit (observed category 3)
    {0xC00032D4u, 1}, // Alarmist / Entomologist / Exterminator / Opportunist / Secret Compartment (+Afterburner/Trick Reload/...)
    {0xC0003604u, 1}, // Mechanized Holsters / Tag!
    {0xC0003944u, 0}, // Volt Battery / Volt Cell
    {0xC0003BBCu, 1}, // Finish the Job / Adrenal Converter / Balancing Act / Heat Siphon / Panic Response / Parting Gift
    {0xC0004094u, 3}, // Cardio Kick / Energy Amp / Inferior Cardio Kick
    {0xC00040C4u, 3}, // Advanced Shield Charge / Inferior Patch Kit / Patch Kit / Shield Charge
};

inline const Hint *hint(std::uint32_t key) {
    if (!valid_key(key)) return nullptr;
    for (const auto &h : hints)
        if (h.key == key) return &h;
    return nullptr;
}

} // namespace baseline::skeleton::item::typekey

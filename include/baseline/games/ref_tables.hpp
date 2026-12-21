#pragma once
// Data tables recovered from ref's payload (2026-12-20, build Dec 19 2026 20:50:44).
// AI display names are baked into ref's .rdata keyed by (type_hash, def_id, name_hash); they do
// not exist as plain text in game memory.  The AI entity component (resolved through the
// master-table handle at entry+0x4C, descriptor id 0x209087E) carries def_id at +0x04 (+ the
// name hash); this table maps it back to the display name for the Enemies category.
#include <cstdint>

namespace baseline::games::ref_tables {

struct AiName {
    std::uint32_t type_hash;
    std::uint32_t def_id;
    std::uint32_t name_hash;
    const char *name;
};

inline constexpr AiName ai_names[] = {
    {0x80A8E093u, 0x80A96705u, 0x4E379230u, "UESC Assault Trooper"},
    {0x80A8E093u, 0x00000000u, 0x60B8992Du, "UESC Ghost"},
    {0x80A8E093u, 0x80A97319u, 0x8D9CB3B4u, "UESC Grenadier"},
    {0x80A8E093u, 0x80A96C46u, 0x2584C361u, "UESC Grenadier Cmdr"},
    {0x80A8E093u, 0x80A636E6u, 0xB924EAC8u, "UESC Recruit"},
    {0x80A8E093u, 0x00000000u, 0xB924EAC8u, "UESC Recruit"},
    {0x80A8E093u, 0x80AB0D66u, 0x9B7A8CFBu, "UESC TOX Warden"},
    // def_ids confirmed from ref's [ai] log lines (name_hash not captured for these)
    {0x80A8E093u, 0x80A97383u, 0u, "UESC Assault Cmdr"},
    {0x80A8E093u, 0x80A62D82u, 0u, "UESC Ghost"},
    {0x80A8E093u, 0x80A97676u, 0u, "UESC Scout"},
    {0x80A8E093u, 0x80A96533u, 0u, "UESC Ghost Cmdr"},
};

inline const char *ai_display_name(std::uint32_t def_id, std::uint32_t name_hash) {
    for (const auto &a : ai_names)
        if (a.name_hash == name_hash && (a.def_id == def_id || a.def_id == 0)) return a.name;
    for (const auto &a : ai_names)
        if (a.def_id == def_id && a.def_id != 0) return a.name;
    return nullptr;
}

} // namespace baseline::games::ref_tables

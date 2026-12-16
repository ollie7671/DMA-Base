#include "baseline/diagnostics/scout.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string("Check failed: ") + #x); } while (false)

using namespace baseline::scout;

template <class F>
void rejects(F f) {
    bool caught = false;
    try { f(); } catch (const std::exception&) { caught = true; }
    CHECK(caught);
}

template <class T>
void put(std::vector<std::uint8_t>& buffer, std::size_t offset, T value) {
    std::memcpy(buffer.data() + offset, &value, sizeof(T));
}

int main() {
    try {
        // Integer parsing and formatting.
        CHECK(parse_u64("0x36AE5348") == 0x36AE5348ULL);
        CHECK(parse_u64("42") == 42);
        rejects([] { parse_u64(""); });
        rejects([] { parse_u64("0x"); });
        rejects([] { parse_u64("12abc"); });
        rejects([] { parse_u64("-1"); });
        CHECK(hex64(0xAB) == "0xAB");
        CHECK(parse_f64("1.5") == 1.5);
        rejects([] { parse_f64("nan"); });
        rejects([] { parse_f64("1.5x"); });

        // Value types.
        CHECK(parse_value_type("u32") == ValueType::U32);
        CHECK(parse_value_type("f64") == ValueType::F64);
        CHECK(!parse_value_type("ptr"));
        CHECK(value_size(ValueType::U8) == 1);
        CHECK(value_size(ValueType::F32) == 4);
        CHECK(value_size(ValueType::F64) == 8);

        // Value scanning over a supplied buffer with alignment.
        std::vector<std::uint8_t> buffer(64, 0);
        put<std::uint32_t>(buffer, 8, 3);
        put<std::uint32_t>(buffer, 12, 3);
        put<std::uint32_t>(buffer, 17, 3); // unaligned, skipped for 4-byte alignment
        put<float>(buffer, 24, -149.09111f);
        put<float>(buffer, 28, 13.7245f);
        put<double>(buffer, 32, -64.217201232910156);
        put<double>(buffer, 40, 5.0);
        const auto u32hits = scan_values(buffer.data(), buffer.size(), 0x1000, ValueType::U32, 4, 3, 0);
        CHECK(u32hits.size() == 2 && u32hits[0] == 0x1008 && u32hits[1] == 0x100C);
        const auto f32hits = scan_values(buffer.data(), buffer.size(), 0x2000, ValueType::F32, 4, -149.091, 0.001);
        CHECK(f32hits.size() == 1 && f32hits[0] == 0x2018);
        const auto f64hits = scan_values(buffer.data(), buffer.size(), 0x3000, ValueType::F64, 4, -64.2172, 0.0001);
        CHECK(f64hits.size() == 1 && f64hits[0] == 0x3020);
        CHECK(scan_values(nullptr, 0, 0, ValueType::U32, 4, 0, 0).empty());
        CHECK(scan_values(buffer.data(), buffer.size(), 0, ValueType::U32, 0, 3, 0).empty());

        // Pointer scanning: aligned 8-byte slots inside [lo, hi).
        put<std::uint64_t>(buffer, 48, 0x000001F000012340ULL);
        put<std::uint64_t>(buffer, 56, 0x000001F000012440ULL);
        const auto ptrhits = scan_pointers(buffer.data(), buffer.size(), 0x4000, 0x1F000012000ULL, 0x1F000012400ULL);
        CHECK(ptrhits.size() == 1 && ptrhits[0] == 0x4030);
        CHECK(scan_pointers(buffer.data(), buffer.size(), 0x4000, 0x1F000012400ULL, 0x1F000012000ULL).empty());
        CHECK(scan_pointers(buffer.data(), buffer.size(), 0x4000, 0x1F000012000ULL, 0x1F000012400ULL, 4).empty());
        CHECK(looks_like_pointer(0x000001F000012340ULL));
        CHECK(!looks_like_pointer(0));
        CHECK(!looks_like_pointer(0x800000000000ULL));
        CHECK(!looks_like_pointer(0xFFFF800000000000ULL));
        CHECK(!looks_like_pointer(0x000001F000012343ULL));

        // Change detection.
        std::vector<std::uint8_t> first(32, 0), second(32, 0);
        put<float>(first, 4, 1.0f); put<float>(first, 8, 2.0f); put<float>(first, 12, 3.0f);
        put<float>(second, 4, 1.0f); put<float>(second, 8, 2.5f); put<float>(second, 12, 3.0f);
        const auto changes = scan_changed(first.data(), second.data(), first.size(), 4, 4);
        CHECK(changes.size() == 1 && changes[0] == 8);
        CHECK(scan_changed(first.data(), second.data(), first.size(), 0, 4).empty());

        // Minimal synthetic PE: MZ, e_lfanew=0x80, one section ".data".
        std::vector<std::uint8_t> pe(0x400, 0);
        pe[0] = 'M'; pe[1] = 'Z';
        put<std::uint32_t>(pe, 0x3C, 0x80);
        std::memcpy(pe.data() + 0x80, "PE\0\0", 4);
        put<std::uint16_t>(pe, 0x80 + 6, 1);       // NumberOfSections
        put<std::uint16_t>(pe, 0x80 + 20, 0xF0);   // SizeOfOptionalHeader
        put<std::uint32_t>(pe, 0x80 + 24 + 56, 0x20000); // SizeOfImage
        const std::size_t section = 0x80 + 24 + 0xF0;
        std::memcpy(pe.data() + section, ".data", 5);
        put<std::uint32_t>(pe, section + 8, 0x5000);  // VirtualSize
        put<std::uint32_t>(pe, section + 12, 0x10000); // VirtualAddress
        put<std::uint32_t>(pe, section + 16, 0x4000); // SizeOfRawData
        put<std::uint32_t>(pe, section + 20, 0x200);  // PointerToRawData
        put<std::uint32_t>(pe, section + 36, 0xC0000040);
        const auto info = parse_pe(pe.data(), pe.size());
        CHECK(info.valid);
        CHECK(info.image_size == 0x20000);
        CHECK(info.sections.size() == 1);
        CHECK(info.sections[0].name == ".data");
        CHECK(info.sections[0].virtual_address == 0x10000);
        CHECK(info.sections[0].virtual_size == 0x5000);
        CHECK(info.sections[0].raw_size == 0x4000);
        CHECK(info.sections[0].raw_offset == 0x200);
        CHECK(!parse_pe(pe.data(), 0x10).valid);
        pe[0] = 'X';
        CHECK(!parse_pe(pe.data(), pe.size()).valid);

        // Printable string extraction (ASCII and UTF-16LE) with minimum length.
        {
            std::vector<std::uint8_t> text(64, 0);
            // ASCII "Player_42" at offset 4.
            std::memcpy(text.data() + 4, "Player_42", 9);
            // UTF-16LE "Bob" at offset 24 (4 wide chars, 8 bytes).
            const wchar_t* wide = L"Bob!";
            std::memcpy(text.data() + 24, wide, 8);
            // Short ASCII "ab" at 40 (below min_len 4).
            text[40] = 'a'; text[41] = 'b';
            const auto found = find_strings(text.data(), text.size(), 0x5000, 4);
            CHECK(found.size() == 2);
            CHECK(found[0].address == 0x5004 && !found[0].utf16 && found[0].text == "Player_42");
            CHECK(found[1].address == 0x5018 && found[1].utf16 && found[1].text == "Bob!");
            const auto short_found = find_strings(text.data(), text.size(), 0x5000, 2);
            CHECK(short_found.size() == 3);
            CHECK(short_found[1].address == 0x5018 && short_found[1].utf16 && short_found[1].text == "Bob!");
            CHECK(short_found[2].address == 0x5028 && !short_found[2].utf16 && short_found[2].text == "ab");
            CHECK(find_strings(nullptr, 0, 0, 4).empty());
            CHECK(find_strings(text.data(), text.size(), 0, 0).empty());
        }
        std::cout << "scout tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}

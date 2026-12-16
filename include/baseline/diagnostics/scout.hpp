#pragma once
// Portable, read-only memory analysis helpers used by offset discovery.
// No process, OS or hardware access happens here; callers supply buffers.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace baseline::scout {

inline std::string hex64(std::uint64_t value) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(value));
    return buffer;
}

inline std::uint64_t parse_u64(const std::string& text) {
    if (text.empty()) throw std::invalid_argument("Empty integer");
    const char* first = text.data();
    const char* last = first + text.size();
    int base = 10;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        first += 2;
        base = 16;
    }
    if (first == last) throw std::invalid_argument("Invalid integer: " + text);
    std::uint64_t value = 0;
    auto result = std::from_chars(first, last, value, base);
    if (result.ec != std::errc{} || result.ptr != last)
        throw std::invalid_argument("Invalid integer: " + text);
    return value;
}

inline double parse_f64(const std::string& text) {
    if (text.empty()) throw std::invalid_argument("Empty number");
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(value))
        throw std::invalid_argument("Invalid number: " + text);
    return value;
}

template <class T>
inline T load_le(const std::uint8_t* p) {
    T value{};
    std::memcpy(&value, p, sizeof(T));
    return value;
}

enum class ValueType { U8, U16, U32, U64, F32, F64 };

inline std::optional<ValueType> parse_value_type(std::string_view name) {
    if (name == "u8") return ValueType::U8;
    if (name == "u16") return ValueType::U16;
    if (name == "u32") return ValueType::U32;
    if (name == "u64") return ValueType::U64;
    if (name == "f32") return ValueType::F32;
    if (name == "f64") return ValueType::F64;
    return std::nullopt;
}

inline std::size_t value_size(ValueType type) {
    switch (type) {
        case ValueType::U8: return 1;
        case ValueType::U16: return 2;
        case ValueType::U32: return 4;
        case ValueType::U64: return 8;
        case ValueType::F32: return 4;
        case ValueType::F64: return 8;
    }
    return 0;
}

inline bool value_matches(const std::uint8_t* p, ValueType type, double target, double tolerance) {
    switch (type) {
        case ValueType::U8: return static_cast<double>(load_le<std::uint8_t>(p)) == target;
        case ValueType::U16: return static_cast<double>(load_le<std::uint16_t>(p)) == target;
        case ValueType::U32: return static_cast<double>(load_le<std::uint32_t>(p)) == target;
        case ValueType::U64: return static_cast<double>(load_le<std::uint64_t>(p)) == target;
        case ValueType::F32: {
            const float v = load_le<float>(p);
            return std::isfinite(v) && std::fabs(static_cast<double>(v) - target) <= tolerance;
        }
        case ValueType::F64: {
            const double v = load_le<double>(p);
            return std::isfinite(v) && std::fabs(v - target) <= tolerance;
        }
    }
    return false;
}

inline std::vector<std::uint64_t> scan_values(const std::uint8_t* data, std::size_t size,
                                              std::uint64_t base, ValueType type,
                                              std::size_t alignment, double target,
                                              double tolerance) {
    std::vector<std::uint64_t> hits;
    const std::size_t width = value_size(type);
    if (!data || alignment == 0 || width == 0 || size < width) return hits;
    for (std::size_t offset = 0; offset + width <= size; offset += alignment)
        if (value_matches(data + offset, type, target, tolerance))
            hits.push_back(base + offset);
    return hits;
}

inline bool looks_like_pointer(std::uint64_t value) {
    return value >= 0x10000ULL && value < 0x800000000000ULL && (value & 0x7) == 0;
}

inline std::vector<std::uint64_t> scan_pointers(const std::uint8_t* data, std::size_t size,
                                                std::uint64_t base, std::uint64_t lo,
                                                std::uint64_t hi, std::size_t alignment = 8) {
    std::vector<std::uint64_t> hits;
    if (!data || alignment < 8 || size < 8 || hi <= lo) return hits;
    for (std::size_t offset = 0; offset + 8 <= size; offset += alignment) {
        const auto value = load_le<std::uint64_t>(data + offset);
        if (value >= lo && value < hi) hits.push_back(base + offset);
    }
    return hits;
}

inline std::vector<std::uint64_t> scan_changed(const std::uint8_t* a, const std::uint8_t* b,
                                               std::size_t size, std::size_t width,
                                               std::size_t alignment) {
    std::vector<std::uint64_t> offsets;
    if (!a || !b || width == 0 || alignment == 0 || size < width) return offsets;
    for (std::size_t offset = 0; offset + width <= size; offset += alignment)
        if (std::memcmp(a + offset, b + offset, width) != 0) offsets.push_back(offset);
    return offsets;
}

struct SectionInfo {
    std::string name;
    std::uint64_t virtual_address{};
    std::uint64_t virtual_size{};
    std::uint64_t raw_offset{};
    std::uint64_t raw_size{};
    std::uint32_t characteristics{};
};

struct PeInfo {
    bool valid{};
    std::uint32_t image_size{};
    std::vector<SectionInfo> sections;
};

inline PeInfo parse_pe(const std::uint8_t* data, std::size_t size) {
    PeInfo info;
    if (!data || size < 0x40 || data[0] != 'M' || data[1] != 'Z') return info;
    const std::uint32_t lfanew = load_le<std::uint32_t>(data + 0x3C);
    if (static_cast<std::size_t>(lfanew) > size || size - lfanew < 0x18) return info;
    if (std::memcmp(data + lfanew, "PE\0\0", 4) != 0) return info;
    const std::uint16_t sections = load_le<std::uint16_t>(data + lfanew + 6);
    const std::uint16_t optional_size = load_le<std::uint16_t>(data + lfanew + 20);
    if (optional_size < 0x40) return info;
    const std::size_t optional = static_cast<std::size_t>(lfanew) + 24;
    if (optional + optional_size > size) return info;
    info.image_size = load_le<std::uint32_t>(data + optional + 56);
    const std::size_t table = optional + optional_size;
    for (std::uint16_t i = 0; i < sections; ++i) {
        const std::size_t header = table + static_cast<std::size_t>(i) * 40;
        if (header + 40 > size) break;
        SectionInfo s;
        char name[9]{};
        std::memcpy(name, data + header, 8);
        s.name = name;
        s.virtual_size = load_le<std::uint32_t>(data + header + 8);
        s.virtual_address = load_le<std::uint32_t>(data + header + 12);
        s.raw_size = load_le<std::uint32_t>(data + header + 16);
        s.raw_offset = load_le<std::uint32_t>(data + header + 20);
        s.characteristics = load_le<std::uint32_t>(data + header + 36);
        info.sections.push_back(std::move(s));
    }
    info.valid = !info.sections.empty();
    return info;
}

struct StringHit {
    std::uint64_t address{};
    bool utf16{};
    std::string text;
};

// Extracts printable ASCII and UTF-16LE (ASCII-range) runs of at least min_len
// characters. Returns hits ordered by address (ASCII before UTF-16 at equal address).
inline std::vector<StringHit> find_strings(const std::uint8_t* data, std::size_t size,
                                           std::uint64_t base, std::size_t min_len = 4) {
    std::vector<StringHit> hits;
    if (!data || min_len == 0 || size == 0) return hits;
    std::size_t i = 0;
    while (i < size) {
        if (data[i] >= 32 && data[i] < 127) {
            const std::size_t start = i;
            while (i < size && data[i] >= 32 && data[i] < 127) ++i;
            if (i - start >= min_len)
                hits.push_back({base + start, false,
                                std::string(reinterpret_cast<const char*>(data + start), i - start)});
        } else ++i;
    }
    i = 0;
    while (i + 1 < size) {
        if (data[i] >= 32 && data[i] < 127 && data[i + 1] == 0) {
            const std::size_t start = i;
            std::string text;
            while (i + 1 < size && data[i] >= 32 && data[i] < 127 && data[i + 1] == 0) {
                text.push_back(static_cast<char>(data[i]));
                i += 2;
            }
            if (text.size() >= min_len) hits.push_back({base + start, true, std::move(text)});
        } else ++i;
    }
    std::stable_sort(hits.begin(), hits.end(), [](const StringHit& a, const StringHit& b) {
        if (a.address != b.address) return a.address < b.address;
        return !a.utf16 && b.utf16;
    });
    return hits;
}

inline std::string format_float(float value) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%.7g", static_cast<double>(value));
    return buffer;
}

inline std::string format_double(double value) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%.10g", value);
    return buffer;
}

} // namespace baseline::scout

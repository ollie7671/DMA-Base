// Read-only offset discovery CLI for Windows x64 + MemProcFS.
// Every command only issues memory reads / read-only queries; nothing is written to the target.
#include "baseline/platform/memprocfs.hpp"
#include "baseline/diagnostics/scout.hpp"
#include "baseline/diagnostics/discover.hpp"
#include "baseline/games/profile.hpp"
#include "json.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace scout = baseline::scout;
using baseline::Address;
using baseline::MemProcDriver;
using Json = nlohmann::json;

namespace {

std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    std::string current;
    std::stringstream stream(text);
    while (std::getline(stream, current, delimiter)) parts.push_back(current);
    return parts;
}

std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    std::string current;
    bool quoted = false;
    for (const char c : line) {
        if (c == '"') { quoted = !quoted; continue; }
        if (!quoted && std::isspace(static_cast<unsigned char>(c))) {
            if (!current.empty()) { tokens.push_back(current); current.clear(); }
        } else current += c;
    }
    if (quoted) throw std::invalid_argument("Unterminated quote");
    if (!current.empty()) tokens.push_back(current);
    return tokens;
}

Address parse_address(const std::string& text, Address module_base) {
    if (text.rfind("rva:", 0) == 0) return module_base + scout::parse_u64(text.substr(4));
    if (text.rfind("abs:", 0) == 0) return scout::parse_u64(text.substr(4));
    if (!text.empty() && text[0] == '+') return module_base + scout::parse_u64(text.substr(1));
    return scout::parse_u64(text);
}

bool in_module(Address address, Address module_base, std::uint32_t image_size) {
    return address >= module_base && address < module_base + image_size;
}

std::string describe_address(Address address, Address module_base, std::uint32_t image_size) {
    if (in_module(address, module_base, image_size))
        return scout::hex64(address) + " (rva " + scout::hex64(address - module_base) + ")";
    return scout::hex64(address);
}

scout::PeInfo read_pe(const MemProcDriver& driver) {
    const Address base = driver.module_base();
    std::vector<std::uint8_t> header(0x4000);
    std::size_t got = 0;
    if (!driver.read_memory(base, header.data(), header.size(), &got)) {
        header.assign(0x1000, 0);
        if (!driver.read_memory(base, header.data(), header.size(), &got))
            throw std::runtime_error("Cannot read PE header at module base");
    }
    auto info = scout::parse_pe(header.data(), header.size());
    if (!info.valid) throw std::runtime_error("Module base does not contain a readable PE header");
    return info;
}

struct Context {
    MemProcDriver driver;
    scout::PeInfo pe;
    std::string process, module;
    Context(const std::string& runtime, const std::string& process_name, const std::string& module_name)
        : driver(runtime, process_name, module_name), pe(read_pe(driver)), process(process_name), module(module_name) {}
    Address base() const { return driver.module_base(); }
};

struct Range {
    Address address{};
    std::size_t size{};
    std::string label;
};

Range resolve_range(const std::string& spec, Address base, const scout::PeInfo& pe) {
    if (spec == "image") return {base, pe.image_size, "image"};
    if (spec == "data" || spec == "rdata") {
        const std::string wanted = "." + spec;
        for (const auto& s : pe.sections) {
            if (s.name == wanted) {
                const std::uint64_t size = std::max(s.virtual_size, s.raw_size);
                if (size == 0 || size > 0x40000000ULL) break;
                return {base + s.virtual_address, static_cast<std::size_t>(size), spec + " section " + wanted};
            }
        }
        throw std::runtime_error("Section not found: " + wanted + " (use rva:START:SIZE)");
    }
    if (spec.rfind("rva:", 0) == 0 || spec.rfind("abs:", 0) == 0) {
        const bool relative = spec.rfind("rva:", 0) == 0;
        const auto parts = split(spec.substr(4), ':');
        if (parts.size() != 2) throw std::invalid_argument("Range must be rva:START:SIZE or abs:START:SIZE");
        const Address start = scout::parse_u64(parts[0]);
        const std::uint64_t size = scout::parse_u64(parts[1]);
        if (size == 0 || size > 0x40000000ULL) throw std::invalid_argument("Range size out of bounds");
        return {relative ? base + start : start, static_cast<std::size_t>(size), spec};
    }
    throw std::invalid_argument("Unknown range spec: " + spec);
}

std::vector<Range> resolve_ranges(const std::string& spec, const MemProcDriver& driver,
                                  Address base, const scout::PeInfo& pe) {
    if (spec == "heaps" || spec == "private") {
        const bool want_heap = spec == "heaps";
        const auto regions = driver.regions();
        if (regions.empty()) throw std::runtime_error("No VAD entries returned by MemProcFS");
        std::vector<std::pair<Address, Address>> spans;
        for (const auto& r : regions) {
            if (r.end <= r.start) continue;
            if (want_heap ? !r.heap : !r.private_memory) continue;
            spans.emplace_back(r.start, r.end);
        }
        std::sort(spans.begin(), spans.end());
        std::vector<Range> out;
        for (const auto& s : spans) {
            if (!out.empty() && s.first <= out.back().address + out.back().size) {
                const Address merged_end = std::max(out.back().address + out.back().size, s.second);
                out.back().size = static_cast<std::size_t>(merged_end - out.back().address);
            } else {
                const auto size = s.second - s.first;
                if (size > 0x40000000ULL) continue;
                out.push_back({s.first, static_cast<std::size_t>(size), spec});
            }
        }
        if (out.empty()) throw std::runtime_error(std::string("No ") + spec + " regions found");
        return out;
    }
    return {resolve_range(spec, base, pe)};
}

struct ReadResult {
    std::vector<std::uint8_t> data;
    std::size_t failed_bytes{};
    std::size_t failed_chunks{};
};

ReadResult read_range(const MemProcDriver& driver, Address address, std::size_t size, bool cached) {
    ReadResult result;
    result.data.assign(size, 0);
    constexpr std::size_t chunk = 1024u * 1024u;
    constexpr std::size_t subchunk = 64u * 1024u;
    for (std::size_t offset = 0; offset < size; offset += chunk) {
        const std::size_t length = std::min(chunk, size - offset);
        std::size_t got = 0;
        if (driver.read_memory(address + offset, result.data.data() + offset, length, &got, cached)) continue;
        // Salvage readable pages inside a partially invalid range.
        for (std::size_t inner = 0; inner < length; inner += subchunk) {
            const std::size_t part = std::min(subchunk, length - inner);
            if (!driver.read_memory(address + offset + inner, result.data.data() + offset + inner, part, &got, cached)) {
                result.failed_bytes += part;
                ++result.failed_chunks;
            }
        }
    }
    return result;
}

std::string typed_text(const std::uint8_t* p, const std::string& type) {
    std::ostringstream out;
    if (type == "u8") out << scout::load_le<std::uint8_t>(p);
    else if (type == "u16") out << scout::load_le<std::uint16_t>(p);
    else if (type == "u32") out << scout::load_le<std::uint32_t>(p)
                                << " (" << scout::hex64(scout::load_le<std::uint32_t>(p)) << ")";
    else if (type == "u64" || type == "ptr") out << scout::hex64(scout::load_le<std::uint64_t>(p));
    else if (type == "f32") out << scout::format_float(scout::load_le<float>(p));
    else if (type == "f64") out << scout::format_double(scout::load_le<double>(p));
    else if (type == "vec3f32") {
        const float x = scout::load_le<float>(p), y = scout::load_le<float>(p + 4),
                    z = scout::load_le<float>(p + 8);
        out << scout::format_float(x) << ", " << scout::format_float(y) << ", " << scout::format_float(z);
    } else if (type == "vec3f64") {
        const double x = scout::load_le<double>(p), y = scout::load_le<double>(p + 8),
                     z = scout::load_le<double>(p + 16);
        out << scout::format_double(x) << ", " << scout::format_double(y) << ", " << scout::format_double(z);
    } else if (type == "mat4f32") {
        for (int row = 0; row < 4; ++row) {
            out << (row ? "\n  " : "  ");
            for (int col = 0; col < 4; ++col)
                out << scout::format_float(scout::load_le<float>(p + (row * 4 + col) * 4)) << (col == 3 ? "" : " ");
        }
    } else throw std::invalid_argument("Unknown type: " + type);
    return out.str();
}

std::size_t typed_size(const std::string& type) {
    if (type == "u8") return 1;
    if (type == "u16") return 2;
    if (type == "u32" || type == "f32") return 4;
    if (type == "u64" || type == "ptr" || type == "f64") return 8;
    if (type == "vec3f32") return 12;
    if (type == "vec3f64") return 24;
    if (type == "mat4f32") return 64;
    if (type.rfind("bytes:", 0) == 0) return static_cast<std::size_t>(scout::parse_u64(type.substr(6)));
    throw std::invalid_argument("Unknown type: " + type);
}

// Follows a chained-records-v1 pointer chain: read the pointer stored at
// root_addr to get the first object, then for each hop read the pointer at
// object + hop. The returned object is the base for field offsets.
bool follow_profile_chain(const MemProcDriver& driver, Address root_addr, const std::vector<Address>& hops,
                          Address& object, std::string& error, std::ostream* log = nullptr) {
    std::uint64_t pointer = 0;
    if (!driver.read_memory(root_addr, &pointer, sizeof(pointer))) {
        error = "root pointer read failed at " + scout::hex64(root_addr);
        return false;
    }
    if (log) *log << "hop: read ptr [" << scout::hex64(root_addr) << "] -> " << scout::hex64(pointer) << "\n";
    if (!scout::looks_like_pointer(pointer)) {
        error = "root pointer is not plausible: " + scout::hex64(pointer) + " at " + scout::hex64(root_addr);
        return false;
    }
    Address current = pointer;
    for (const Address hop : hops) {
        const Address address = current + hop;
        if (!driver.read_memory(address, &pointer, sizeof(pointer))) {
            error = "pointer read failed at " + scout::hex64(address);
            return false;
        }
        if (log) *log << "hop: read ptr [" << scout::hex64(address) << "] -> " << scout::hex64(pointer) << "\n";
        if (!scout::looks_like_pointer(pointer)) {
            error = "hop pointer is not plausible: " + scout::hex64(pointer) + " at " + scout::hex64(address);
            return false;
        }
        current = pointer;
    }
    object = current;
    return true;
}

int cmd_info(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() != 1) throw std::invalid_argument("Usage: info");
    std::cout << "pid=" << ctx.driver.pid() << "\n";
    std::cout << "module_base=" << scout::hex64(ctx.base()) << "\n";
    std::cout << "image_size=" << scout::hex64(ctx.pe.image_size) << "\n";
    for (const auto& s : ctx.pe.sections)
        std::cout << "section " << s.name << " rva=" << scout::hex64(s.virtual_address)
                  << " vsize=" << scout::hex64(s.virtual_size) << " raw=" << scout::hex64(s.raw_offset)
                  << " rawsize=" << scout::hex64(s.raw_size)
                  << " flags=0x" << std::hex << s.characteristics << std::dec << "\n";
    return 0;
}

int cmd_regions(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() > 2) throw std::invalid_argument("Usage: regions [all|heap|private|image|stack]");
    const std::string filter = t.size() == 2 ? t[1] : "all";
    if (filter != "all" && filter != "heap" && filter != "private" && filter != "image" && filter != "stack")
        throw std::invalid_argument("Unknown region filter: " + filter);
    const auto regions = ctx.driver.regions();
    std::size_t shown = 0;
    std::ostringstream lines;
    for (const auto& r : regions) {
        if (filter == "heap" && !r.heap) continue;
        if (filter == "private" && !r.private_memory) continue;
        if (filter == "image" && !r.image) continue;
        if (filter == "stack" && !r.stack) continue;
        lines << scout::hex64(r.start) << "-" << scout::hex64(r.end) << " size=" << scout::hex64(r.end - r.start)
              << " heap=" << (r.heap ? 1 : 0) << " private=" << (r.private_memory ? 1 : 0)
              << " image=" << (r.image ? 1 : 0) << " stack=" << (r.stack ? 1 : 0)
              << " prot=0x" << std::hex << r.protection << std::dec;
        if (!r.description.empty()) lines << " " << r.description;
        lines << "\n";
        ++shown;
    }
    std::cout << "regions total=" << regions.size() << " filter=" << filter << " shown=" << shown << "\n";
    std::cout << lines.str();
    return 0;
}

int cmd_chain(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 3 || t.size() > 5)
        throw std::invalid_argument("Usage: chain <addr> <hops|-> [field=0] [type=u64]");
    const auto& pe = ctx.pe;
    const Address base = ctx.base();
    Address current = parse_address(t[1], base);
    Address field = 0;
    std::string type = "u64";
    if (t.size() >= 4) field = scout::parse_u64(t[3]);
    if (t.size() == 5) type = t[4];
    const std::size_t width = typed_size(type);
    if (t[2] != "-") {
        std::vector<Address> hops;
        for (const auto& hop_text : split(t[2], ',')) hops.push_back(scout::parse_u64(hop_text));
        std::cout << "root=" << describe_address(current, base, pe.image_size) << "\n";
        Address object = 0;
        std::string error;
        if (!follow_profile_chain(ctx.driver, current, hops, object, error, &std::cout))
            throw std::runtime_error(error);
        current = object;
        std::cout << "object=" << describe_address(current, base, pe.image_size) << "\n";
    } else {
        std::cout << "root=" << describe_address(current, base, pe.image_size) << " (direct, no dereference)\n";
    }
    current += field;
    std::vector<std::uint8_t> bytes(width);
    if (!ctx.driver.read_memory(current, bytes.data(), bytes.size()))
        throw std::runtime_error("Final read failed at " + scout::hex64(current) + " (" + std::to_string(width) + " bytes)");
    std::cout << "field: [" << describe_address(current, base, pe.image_size) << "] +" << scout::hex64(field)
              << " type=" << type << "\n";
    if (type.rfind("bytes:", 0) == 0) {
        for (std::size_t i = 0; i < bytes.size(); ++i)
            std::cout << (i % 16 == 0 ? "\n  " : " ") << std::hex << std::setw(2) << std::setfill('0')
                      << static_cast<unsigned>(bytes[i]) << std::dec << std::setfill(' ');
        std::cout << "\n";
    } else {
        std::cout << "value: " << typed_text(bytes.data(), type) << "\n";
    }
    return 0;
}

int cmd_watch(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 3 || t.size() > 7)
        throw std::invalid_argument("Usage: watch <addr> <hops|-> [field=0] [type=u64] [count=10] [interval_ms=250]");
    const Address base = ctx.base();
    Address current = parse_address(t[1], base);
    const Address field = t.size() >= 4 ? scout::parse_u64(t[3]) : 0;
    const std::string type = t.size() >= 5 ? t[4] : "u64";
    const std::size_t width = typed_size(type);
    const std::size_t count = t.size() >= 6 ? static_cast<std::size_t>(scout::parse_u64(t[5])) : 10;
    const std::size_t interval = t.size() >= 7 ? static_cast<std::size_t>(scout::parse_u64(t[6])) : 250;
    if (count == 0 || count > 10000) throw std::invalid_argument("watch count must be 1..10000");
    if (interval > 60000) throw std::invalid_argument("watch interval_ms must be 0..60000");
    if (t[2] != "-") {
        std::vector<Address> hops;
        for (const auto& hop_text : split(t[2], ',')) hops.push_back(scout::parse_u64(hop_text));
        Address object = 0;
        std::string error;
        if (!follow_profile_chain(ctx.driver, current, hops, object, error))
            throw std::runtime_error(error);
        current = object;
    }
    current += field;
    std::cout << "watch target=" << describe_address(current, base, ctx.pe.image_size) << " field=+" << scout::hex64(field)
              << " type=" << type << " count=" << count << " interval_ms=" << interval << "\n";
    for (std::size_t i = 0; i < count; ++i) {
        std::vector<std::uint8_t> bytes(width);
        if (!ctx.driver.read_memory(current, bytes.data(), bytes.size())) {
            std::cout << "[" << i << "] read failed at " << scout::hex64(current) << "\n";
        } else if (type.rfind("bytes:", 0) == 0) {
            std::cout << "[" << i << "] bytes";
            for (const auto b : bytes) {
                char buf[8]{};
                std::snprintf(buf, sizeof(buf), " %02X", static_cast<unsigned>(b));
                std::cout << buf;
            }
            std::cout << "\n";
        } else {
            std::cout << "[" << i << "] " << typed_text(bytes.data(), type) << "\n";
        }
        std::cout << std::flush;
        if (i + 1 < count && interval > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(interval));
    }
    return 0;
}

int cmd_strings(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 3 || t.size() > 4)
        throw std::invalid_argument("Usage: strings <addr> <size> [min_len=4]");
    const Address base = ctx.base();
    const Address address = parse_address(t[1], base);
    const std::size_t size = static_cast<std::size_t>(scout::parse_u64(t[2]));
    const std::size_t min_len = t.size() > 3 ? static_cast<std::size_t>(scout::parse_u64(t[3])) : 4;
    if (size == 0 || size > 0x100000) throw std::invalid_argument("strings size must be 1..0x100000");
    if (min_len < 2 || min_len > 256) throw std::invalid_argument("strings min_len must be 2..256");
    const auto result = read_range(ctx.driver, address, size, false);
    const auto hits = scout::find_strings(result.data.data(), result.data.size(), address, min_len);
    std::cout << "strings addr=" << describe_address(address, base, ctx.pe.image_size)
              << " size=" << scout::hex64(size) << " min_len=" << min_len
              << " failed_bytes=" << result.failed_bytes << " hits=" << hits.size() << "\n";
    const std::size_t limit = 512;
    for (std::size_t i = 0; i < hits.size() && i < limit; ++i) {
        std::string escaped;
        for (const char c : hits[i].text) {
            if (c == '"' || c == '\\') escaped += '\\';
            escaped += c;
        }
        std::cout << "+" << scout::hex64(hits[i].address - address) << " "
                  << (hits[i].utf16 ? "utf16" : "ascii") << " len=" << hits[i].text.size()
                  << " \"" << escaped << "\"\n";
    }
    if (hits.size() > limit) std::cout << "  ... " << (hits.size() - limit) << " more strings not shown\n";
    return 0;
}

int cmd_dump(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 2)
        throw std::invalid_argument("Usage: dump <addr> [size=0x100] [--save file]");
    const auto& pe = ctx.pe;
    const Address base = ctx.base();
    const Address address = parse_address(t[1], base);
    std::size_t size = 0x100;
    std::string save_path;
    for (std::size_t i = 2; i < t.size(); ++i) {
        if (t[i] == "--save" && i + 1 < t.size()) save_path = t[++i];
        else size = static_cast<std::size_t>(scout::parse_u64(t[i]));
    }
    if (size == 0) throw std::invalid_argument("Dump size must be non-zero");
    if (size > 0x100000) throw std::invalid_argument("Dump size limit is 0x100000 bytes per call");
    auto result = read_range(ctx.driver, address, size, false);
    std::cout << "dump addr=" << describe_address(address, base, pe.image_size)
              << " size=" << scout::hex64(size) << " failed_bytes=" << result.failed_bytes << "\n";
    for (std::size_t offset = 0; offset < size; offset += 16) {
        std::cout << scout::hex64(address + offset) << "  ";
        for (std::size_t i = 0; i < 16; ++i) {
            if (offset + i < size) {
                std::cout << std::hex << std::setw(2) << std::setfill('0')
                          << static_cast<unsigned>(result.data[offset + i]) << std::dec << std::setfill(' ') << ' ';
            } else std::cout << "   ";
        }
        std::cout << "|";
        for (std::size_t i = 0; i < 16 && offset + i < size; ++i) {
            const auto c = result.data[offset + i];
            std::cout << (c >= 32 && c < 127 ? static_cast<char>(c) : '.');
        }
        std::cout << "|\n";
    }
    // Pointer, float32 and float64 annotations for the same bytes.
    for (std::size_t offset = 0; offset + 8 <= size; offset += 8) {
        const auto value = scout::load_le<std::uint64_t>(result.data.data() + offset);
        const float f32 = scout::load_le<float>(result.data.data() + offset);
        const float f32b = scout::load_le<float>(result.data.data() + offset + 4);
        const double f64 = scout::load_le<double>(result.data.data() + offset);
        if (scout::looks_like_pointer(value)) {
            std::cout << "  +" << scout::hex64(offset) << " ptr -> "
                      << describe_address(value, base, pe.image_size) << "\n";
        } else {
            if (std::isfinite(f32) && std::fabs(f32) > 1e-6f && std::fabs(f32) < 1e7f)
                std::cout << "  +" << scout::hex64(offset) << " f32 " << scout::format_float(f32) << "\n";
            if (std::isfinite(f32b) && std::fabs(f32b) > 1e-6f && std::fabs(f32b) < 1e7f)
                std::cout << "  +" << scout::hex64(offset + 4) << " f32 " << scout::format_float(f32b) << "\n";
            if (std::isfinite(f64) && std::fabs(f64) > 1e-6 && std::fabs(f64) < 1e7)
                std::cout << "  +" << scout::hex64(offset) << " f64 " << scout::format_double(f64) << "\n";
        }
    }
    if (!save_path.empty()) {
        std::ofstream file(save_path, std::ios::binary);
        if (!file) throw std::runtime_error("Cannot write " + save_path);
        file.write(reinterpret_cast<const char*>(result.data.data()), static_cast<std::streamsize>(result.data.size()));
        std::cout << "saved=" << save_path << " address=" << scout::hex64(address) << " size=" << size << "\n";
    }
    if (result.failed_bytes) throw std::runtime_error("Dump had unreadable bytes: " + std::to_string(result.failed_bytes));
    return 0;
}

int cmd_dumpmodule(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() != 2) throw std::invalid_argument("Usage: dumpmodule <out-file>");
    const auto& pe = ctx.pe;
    const Address base = ctx.base();
    const std::size_t size = pe.image_size;
    if (size == 0 || size > 0x80000000ULL) throw std::invalid_argument("Unexpected module image size");
    const auto started = std::chrono::steady_clock::now();
    auto result = read_range(ctx.driver, base, size, true);
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::ofstream file(t[1], std::ios::binary);
    if (!file) throw std::runtime_error("Cannot write " + t[1]);
    file.write(reinterpret_cast<const char*>(result.data.data()), static_cast<std::streamsize>(result.data.size()));
    if (!file) throw std::runtime_error("Write failed: " + t[1]);
    std::cout << "dumpmodule saved=" << t[1] << " base=" << scout::hex64(base)
              << " size=" << scout::hex64(size) << " failed_bytes=" << result.failed_bytes
              << " failed_chunks=" << result.failed_chunks << " seconds=" << std::fixed
              << std::setprecision(1) << elapsed << "\n";
    return result.failed_bytes ? 1 : 0;
}

int cmd_scan(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 4 || t.size() > 5)
        throw std::invalid_argument("Usage: scan <range> <type> <value> [tolerance=0]");
    const auto type = scout::parse_value_type(t[2]);
    if (!type) throw std::invalid_argument("Scan type must be u8/u16/u32/u64/f32/f64");
    const bool floating = *type == scout::ValueType::F32 || *type == scout::ValueType::F64;
    const double target = floating ? scout::parse_f64(t[3])
                                   : static_cast<double>(scout::parse_u64(t[3]));
    const double tolerance = t.size() > 4 ? scout::parse_f64(t[4]) : 0.0;
    const auto ranges = resolve_ranges(t[1], ctx.driver, ctx.base(), ctx.pe);
    std::vector<Address> hits;
    std::size_t failed_bytes = 0;
    std::size_t scanned = 0;
    for (const auto& range : ranges) {
        const auto result = read_range(ctx.driver, range.address, range.size, true);
        failed_bytes += result.failed_bytes;
        scanned += range.size;
        const auto part = scout::scan_values(result.data.data(), result.data.size(), range.address,
                                             *type, scout::value_size(*type), target, tolerance);
        hits.insert(hits.end(), part.begin(), part.end());
    }
    std::cout << "scan range=" << t[1] << " regions=" << ranges.size() << " bytes=" << scout::hex64(scanned)
              << " type=" << t[2] << " value=" << t[3] << " tolerance=" << tolerance
              << " failed_bytes=" << failed_bytes << " hits=" << hits.size() << "\n";
    const std::size_t limit = 256;
    for (std::size_t i = 0; i < hits.size() && i < limit; ++i)
        std::cout << describe_address(hits[i], ctx.base(), ctx.pe.image_size) << "\n";
    if (hits.size() > limit) std::cout << "  ... " << (hits.size() - limit) << " more hits not shown\n";
    return 0;
}

int cmd_ptrscan(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 4 || t.size() > 5)
        throw std::invalid_argument("Usage: ptrscan <range> <lo> <hi> [align=8]");
    const Address base = ctx.base();
    const Address lo = parse_address(t[2], base);
    const Address hi = parse_address(t[3], base);
    const std::size_t align = t.size() > 4 ? static_cast<std::size_t>(scout::parse_u64(t[4])) : 8;
    const auto ranges = resolve_ranges(t[1], ctx.driver, base, ctx.pe);
    std::vector<std::pair<Address, Address>> hits; // slot, value
    std::size_t failed_bytes = 0;
    for (const auto& range : ranges) {
        const auto result = read_range(ctx.driver, range.address, range.size, true);
        failed_bytes += result.failed_bytes;
        for (const auto slot : scout::scan_pointers(result.data.data(), result.data.size(), range.address, lo, hi, align)) {
            std::uint64_t value = 0;
            std::memcpy(&value, result.data.data() + (slot - range.address), sizeof(value));
            hits.emplace_back(slot, value);
        }
    }
    std::cout << "ptrscan range=" << t[1] << " regions=" << ranges.size() << " targets=[" << scout::hex64(lo)
              << "," << scout::hex64(hi) << ") failed_bytes=" << failed_bytes << " hits=" << hits.size() << "\n";
    const std::size_t limit = 256;
    for (std::size_t i = 0; i < hits.size() && i < limit; ++i)
        std::cout << "slot " << describe_address(hits[i].first, base, ctx.pe.image_size) << " -> "
                  << scout::hex64(hits[i].second) << "\n";
    if (hits.size() > limit) std::cout << "  ... " << (hits.size() - limit) << " more hits not shown\n";
    return 0;
}

int cmd_findptr(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() < 3 || t.size() > 5)
        throw std::invalid_argument("Usage: findptr <range> <target> [max_delta=0x1000] [max_hits=256]");
    const Address base = ctx.base();
    const Address target = parse_address(t[2], base);
    const Address delta = t.size() > 3 ? scout::parse_u64(t[3]) : 0x1000;
    const std::size_t limit = t.size() > 4 ? static_cast<std::size_t>(scout::parse_u64(t[4])) : 256;
    const Address lo = target > delta ? target - delta : 0x10000ULL;
    const Address hi = target + delta;
    const auto ranges = resolve_ranges(t[1], ctx.driver, base, ctx.pe);
    struct Hit { Address slot; Address value; };
    std::vector<Hit> hits;
    std::size_t failed_bytes = 0;
    for (const auto& range : ranges) {
        const auto result = read_range(ctx.driver, range.address, range.size, true);
        failed_bytes += result.failed_bytes;
        for (const auto slot : scout::scan_pointers(result.data.data(), result.data.size(), range.address, lo, hi, 8)) {
            std::uint64_t value = 0;
            std::memcpy(&value, result.data.data() + (slot - range.address), sizeof(value));
            hits.push_back({slot, value});
        }
    }
    std::cout << "findptr range=" << t[1] << " regions=" << ranges.size() << " target=" << scout::hex64(target)
              << " window=[" << scout::hex64(lo) << "," << scout::hex64(hi) << ") failed_bytes=" << failed_bytes
              << " hits=" << hits.size() << "\n";
    for (std::size_t i = 0; i < hits.size() && i < limit; ++i) {
        const std::int64_t d = static_cast<std::int64_t>(hits[i].value) - static_cast<std::int64_t>(target);
        std::cout << "slot " << describe_address(hits[i].slot, base, ctx.pe.image_size) << " -> "
                  << scout::hex64(hits[i].value) << " (delta " << (d >= 0 ? "+" : "-") << scout::hex64(
                      static_cast<Address>(d >= 0 ? d : -d)) << ")\n";
    }
    if (hits.size() > limit) std::cout << "  ... " << (hits.size() - limit) << " more hits not shown\n";
    return 0;
}

// ---- Interactive discovery wizard (discover) ----

std::string fmt_num(double v, int precision = 4) {
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%.*f", precision, v);
    return buffer;
}

Json finite_number(double v) { return std::isfinite(v) ? Json(v) : Json(nullptr); }

Json json_array_f(const float* p, std::size_t n) {
    Json a = Json::array();
    for (std::size_t i = 0; i < n; ++i) a.push_back(finite_number(p[i]));
    return a;
}

Json json_vec3(const scout::Vec3d& v) { return Json::array({finite_number(v[0]), finite_number(v[1]), finite_number(v[2])}); }

void prompt_enter(const std::string& text) {
    std::cout << text << " [press Enter] " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) throw std::runtime_error("Input ended while waiting for Enter");
}

struct DiscoverOptions {
    std::string profile;
    bool have_cli_camera=false;
    Address camera_rva=0, view_offset=0x10, projection_offset=0x50;
    std::vector<Address> hops;
    bool have_cam_pos=false;
    Address cam_pos_offset=0;
    bool skip_camera=false, skip_entities=false, skip_position=false, save_bins=false;
    bool confirm=false;
    double timed=0.0; // >0: movement/waits capture automatically after this many seconds
    std::optional<unsigned> count;
    std::size_t actor_size=0x1000;
    std::string out="scout-out/discover-report.json";
    std::string write_profile;
    std::size_t root_limit=2000;
};

DiscoverOptions parse_discover_options(const std::vector<std::string>& t) {
    DiscoverOptions o;
    for (std::size_t i = 1; i < t.size(); ++i) {
        const auto& a = t[i];
        auto need = [&](const char* name) -> const std::string& {
            if (i + 1 >= t.size()) throw std::invalid_argument(std::string("Missing value for ") + name);
            return t[++i];
        };
        if (a == "--profile") o.profile = need("--profile");
        else if (a == "--camera-rva") { o.have_cli_camera = true; o.camera_rva = scout::parse_u64(need("--camera-rva")); }
        else if (a == "--hops") {
            o.have_cli_camera = true;
            const auto& text = need("--hops");
            o.hops.clear();
            if (text != "-") for (const auto& part : split(text, ',')) o.hops.push_back(scout::parse_u64(part));
        } else if (a == "--view") { o.have_cli_camera = true; o.view_offset = scout::parse_u64(need("--view")); }
        else if (a == "--proj") { o.have_cli_camera = true; o.projection_offset = scout::parse_u64(need("--proj")); }
        else if (a == "--cam-pos") { o.have_cam_pos = true; o.cam_pos_offset = scout::parse_u64(need("--cam-pos")); }
        else if (a == "--count") o.count = static_cast<unsigned>(scout::parse_u64(need("--count")));
        else if (a == "--actor-size") o.actor_size = static_cast<std::size_t>(scout::parse_u64(need("--actor-size")));
        else if (a == "--out") o.out = need("--out");
        else if (a == "--write-profile") o.write_profile = need("--write-profile");
        else if (a == "--timed") o.timed = scout::parse_f64(need("--timed"));
        else if (a == "--confirm") o.confirm = true;
        else if (a == "--root-limit") o.root_limit = static_cast<std::size_t>(scout::parse_u64(need("--root-limit")));
        else if (a == "--save-bins") o.save_bins = true;
        else if (a == "--skip-camera") o.skip_camera = true;
        else if (a == "--skip-entities") o.skip_entities = true;
        else if (a == "--skip-position") o.skip_position = true;
        else throw std::invalid_argument("Unknown discover option: " + a);
    }
    if (o.actor_size < 64 || o.actor_size > 0x100000) throw std::invalid_argument("--actor-size must be 64..0x100000");
    if (o.timed < 0.0 || o.timed > 60.0 || (o.timed > 0.0 && o.timed < 0.25))
        throw std::invalid_argument("--timed must be 0 (off) or 0.25..60 seconds");
    return o;
}

// Waits for the user to press Enter, or (when seconds > 0) prints a countdown
// and captures automatically after the given delay.
void wait_or_countdown(const std::string& text, double seconds) {
    if (seconds <= 0.0) {
        prompt_enter(text);
        return;
    }
    std::cout << text << " [captures automatically in " << fmt_num(seconds, 1) << "s]\n" << std::flush;
    const auto started = std::chrono::steady_clock::now();
    const auto total = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::duration<double>(seconds));
    int last_shown = -1;
    while (true) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
        if (elapsed >= total) break;
        const int remaining = static_cast<int>(((total - elapsed).count() + 999) / 1000);
        if (remaining != last_shown) {
            last_shown = remaining;
            std::cout << "  ... capturing in " << remaining << "s\n" << std::flush;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::cout << "  capture now.\n" << std::flush;
}

struct CameraSpec {
    bool available=false, has_cam_pos=false;
    Address root_rva=0, view_offset=0x10, projection_offset=0x50, cam_pos_offset=0;
    std::vector<Address> hops;
};

bool resolve_chain_object(Context& ctx, Address root_addr, const std::vector<Address>& hops, Address& object, std::string& error) {
    return follow_profile_chain(ctx.driver, root_addr, hops, object, error);
}

struct CameraSample {
    bool ok=false, has_pos=false;
    std::array<float,16> view{}, projection{};
    std::array<float,3> position{};
};

CameraSample take_camera_sample(Context& ctx, Address object, const CameraSpec& cam) {
    CameraSample s;
    std::vector<std::uint8_t> view(64), proj(64);
    if (!ctx.driver.read_memory(object + cam.view_offset, view.data(), view.size())) return s;
    if (!ctx.driver.read_memory(object + cam.projection_offset, proj.data(), proj.size())) return s;
    std::memcpy(s.view.data(), view.data(), 64);
    std::memcpy(s.projection.data(), proj.data(), 64);
    s.ok = true;
    if (cam.has_cam_pos) {
        std::uint8_t pos[12]{};
        if (ctx.driver.read_memory(object + cam.cam_pos_offset, pos, sizeof(pos))) {
            s.has_pos = true;
            std::memcpy(s.position.data(), pos, sizeof(pos));
        }
    }
    return s;
}

Json camera_sample_json(const CameraSample& s) {
    Json o;
    o["ok"] = s.ok;
    if (!s.ok) return o;
    o["view"] = json_array_f(s.view.data(), 16);
    o["projection"] = json_array_f(s.projection.data(), 16);
    if (s.has_pos) o["position"] = json_array_f(s.position.data(), 3);
    else o["position"] = nullptr;
    o["view_origin"] = json_vec3(scout::row_vector_view_origin(s.view.data()));
    o["orthonormality_error"] = finite_number(scout::rotation_orthonormality_error(s.view.data()));
    o["rotation_determinant"] = finite_number(scout::rotation_determinant(s.view.data()));
    return o;
}

Json run_camera_phase(Context& ctx, const CameraSpec& cam, double timed) {
    Json j;
    if (!cam.available) {
        j["skipped"] = true;
        j["reason"] = "no camera profile or --camera-rva given";
        return j;
    }
    j["root_rva"] = scout::hex64(cam.root_rva);
    Json hops = Json::array();
    for (const auto hop : cam.hops) hops.push_back(scout::hex64(hop));
    j["hops"] = hops;
    j["view_offset"] = scout::hex64(cam.view_offset);
    j["projection_offset"] = scout::hex64(cam.projection_offset);
    if (cam.has_cam_pos) j["position_offset"] = scout::hex64(cam.cam_pos_offset);
    Address object = 0;
    std::string err;
    if (!resolve_chain_object(ctx, ctx.base() + cam.root_rva, cam.hops, object, err)) {
        j["resolved"] = false;
        j["error"] = err;
        return j;
    }
    j["resolved"] = true;
    j["object"] = scout::hex64(object);
    prompt_enter("Camera stage: look at a fixed scene. Press Enter to capture sample A.");
    const auto a = take_camera_sample(ctx, object, cam);
    if (timed > 0.0)
        wait_or_countdown("Rotate the camera in place WITHOUT walking (about " + fmt_num(timed, 1) + " seconds)", timed);
    else
        prompt_enter("Rotate the camera in place WITHOUT walking, then press Enter to capture sample B.");
    const auto b = take_camera_sample(ctx, object, cam);
    j["samples"] = Json::array({camera_sample_json(a), camera_sample_json(b)});
    if (a.ok && b.ok) {
        const double view_delta = scout::max_matrix_delta(a.view.data(), b.view.data(), 16);
        const double proj_delta = scout::max_matrix_delta(a.projection.data(), b.projection.data(), 16);
        const auto origin_a = scout::row_vector_view_origin(a.view.data());
        const auto origin_b = scout::row_vector_view_origin(b.view.data());
        const double origin_delta = scout::vec3_distance(origin_a, origin_b);
        j["view_max_delta"] = finite_number(view_delta);
        j["projection_max_delta"] = finite_number(proj_delta);
        j["view_changed"] = view_delta > 1e-4;
        j["projection_stable"] = proj_delta < 1e-4;
        j["view_origin_delta"] = finite_number(origin_delta);
        j["view_looks_rigid"] = scout::rotation_orthonormality_error(a.view.data()) < 0.01 &&
                                scout::rotation_orthonormality_error(b.view.data()) < 0.01 &&
                                std::fabs(scout::rotation_determinant(a.view.data()) - 1.0) < 0.01 &&
                                std::fabs(scout::rotation_determinant(b.view.data()) - 1.0) < 0.01;
        if (a.has_pos && b.has_pos) {
            const scout::Vec3d pa{a.position[0], a.position[1], a.position[2]};
            const scout::Vec3d pb{b.position[0], b.position[1], b.position[2]};
            j["camera_position_delta"] = finite_number(scout::vec3_distance(pa, pb));
        }
        if (view_delta > 1e-4 && proj_delta < 1e-4)
            j["assessment"] = "view matrix changed while projection stayed fixed during an in-place turn; consistent with view/projection candidates";
        else if (view_delta > 1e-4)
            j["assessment"] = "view changed and projection also changed; re-test in place or check field offsets";
        else
            j["assessment"] = "view did not change; did you rotate the in-game camera in place, or is the chain stale?";
        std::cout << "camera: resolved object=" << scout::hex64(object) << " view_delta=" << fmt_num(view_delta)
                  << " projection_delta=" << fmt_num(proj_delta) << "\n";
    } else {
        j["error"] = "could not read view/projection bytes";
    }
    return j;
}

struct VadIndex {
    std::vector<MemProcDriver::Region> regions;
    bool in_heap_private(Address v) const {
        for (const auto& r : regions)
            if (v >= r.start && v < r.end) return r.heap || r.private_memory;
        return false;
    }
};

// Returns valid pointer-entry count, -1 if no stride validates. `stride_out` receives the winning stride.
int validate_pointer_array(Context& ctx, const VadIndex& vad, Address base, unsigned count,
                           std::size_t& stride_out, std::vector<Address>& actors) {
    const unsigned entries = std::min(count, 256u);
    if (entries == 0) return -1;
    const unsigned needed = std::max(1u, (entries * 3u + 3u) / 4u);
    for (const std::size_t stride : {std::size_t(8), std::size_t(16)}) {
        std::vector<std::uint8_t> data(static_cast<std::size_t>(entries) * stride, 0);
        if (!ctx.driver.read_memory(base, data.data(), data.size(), nullptr, true)) continue;
        int valid = 0;
        std::vector<Address> found;
        for (unsigned i = 0; i < entries; ++i) {
            const auto value = scout::load_le<std::uint64_t>(data.data() + static_cast<std::size_t>(i) * stride);
            if (value && vad.in_heap_private(value)) {
                ++valid;
                if (found.size() < 8) found.push_back(value);
            }
        }
        if (static_cast<unsigned>(valid) >= needed) {
            stride_out = stride;
            actors = std::move(found);
            return valid;
        }
    }
    return -1;
}

struct EntityResult {
    Json json;
    std::vector<Address> actors;
};

struct EntityCandidate {
    std::string kind;
    Address root_rva=0, object=0;
    Address count_addr=0, count_rva=0, count_offset=0, ptr_slot=0, ptr_slot_rva=0, array_base=0, array_data_offset=0;
    std::string count_type;
    std::size_t stride=0;
    int valid=0;
    std::vector<Address> actors;
};

Json entity_candidate_json(const EntityCandidate& c) {
    Json o;
    o["kind"] = c.kind;
    if (c.kind == "static-array") {
        o["count_addr"] = scout::hex64(c.count_addr);
        o["count_rva"] = scout::hex64(c.count_rva);
        o["ptr_slot"] = scout::hex64(c.ptr_slot);
        o["ptr_slot_rva"] = scout::hex64(c.ptr_slot_rva);
    } else {
        o["root_rva"] = scout::hex64(c.root_rva);
        o["root_hops"] = Json::array();
        o["object"] = scout::hex64(c.object);
        o["count_offset"] = scout::hex64(c.count_offset);
        o["array_data_offset"] = scout::hex64(c.array_data_offset);
    }
    o["count_type"] = c.count_type;
    o["array_base"] = scout::hex64(c.array_base);
    o["stride"] = c.stride;
    o["valid_entries"] = c.valid;
    Json a = Json::array();
    for (const auto actor : c.actors) a.push_back(scout::hex64(actor));
    o["actors"] = a;
    return o;
}

EntityResult run_entity_phase(Context& ctx, const DiscoverOptions& opts) {
    EntityResult result;
    Json j;
    unsigned count = opts.count.value_or(0);
    if (!opts.count) {
        std::cout << "Enter the number of visible actors in a controlled scene (0 to skip): " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) throw std::runtime_error("Input ended while waiting for actor count");
        if (!line.empty()) count = static_cast<unsigned>(scout::parse_u64(line));
    }
    j["requested_count"] = count;
    if (count == 0) {
        j["skipped"] = true;
        j["reason"] = "count 0";
        result.json = std::move(j);
        return result;
    }
    const auto regions = ctx.driver.regions();
    if (regions.empty()) throw std::runtime_error("VAD map unavailable (VMMDLL_Map_GetVadU returned nothing)");
    const VadIndex vad{regions};
    const Range data_range = resolve_range("data", ctx.base(), ctx.pe);
    std::cout << "entity source: scanning .data (" << scout::hex64(data_range.size) << " bytes) for count " << count << "...\n" << std::flush;
    const auto data = read_range(ctx.driver, data_range.address, data_range.size, true);
    if (data.failed_bytes == data_range.size) throw std::runtime_error(".data section unreadable");
    const auto hits32 = scout::scan_values(data.data.data(), data.data.size(), data_range.address,
                                           scout::ValueType::U32, 4, static_cast<double>(count), 0);
    const auto hits64 = scout::scan_values(data.data.data(), data.data.size(), data_range.address,
                                           scout::ValueType::U64, 8, static_cast<double>(count), 0);
    j["count_hits_u32"] = hits32.size();
    j["count_hits_u64"] = hits64.size();

    std::vector<EntityCandidate> candidates;
    std::map<std::string, bool> seen;
    auto add_candidate = [&](EntityCandidate c) {
        std::string key = std::to_string(c.stride) + "|" + scout::hex64(c.array_base) + "|" + c.kind + "|" +
                          scout::hex64(c.kind == "static-array" ? c.ptr_slot : c.object + c.array_data_offset) + "|" +
                          scout::hex64(c.kind == "static-array" ? c.count_addr : c.object + c.count_offset);
        if (seen[key]) return;
        seen[key] = true;
        if (candidates.size() < 64) candidates.push_back(std::move(c));
    };

    // Direct search: count value in .data near a heap pointer that holds an actor array.
    std::size_t direct_checked = 0;
    for (const auto& [hits, type_name] : {std::pair<const std::vector<Address>*, const char*>{&hits32, "u32"},
                                          std::pair<const std::vector<Address>*, const char*>{&hits64, "u64"}}) {
        for (std::size_t h = 0; h < hits->size() && h < 128; ++h) {
            const Address hit_addr = (*hits)[h];
            const std::int64_t base8 = static_cast<std::int64_t>(hit_addr & ~Address(7));
            for (std::int64_t d = -0x80; d <= 0x80; d += 8) {
                const std::int64_t slot_signed = base8 + d;
                if (slot_signed < static_cast<std::int64_t>(data_range.address)) continue;
                const Address slot_addr = static_cast<Address>(slot_signed);
                if (slot_addr + 8 > data_range.address + data_range.size) continue;
                const auto value = scout::load_le<std::uint64_t>(data.data.data() + (slot_addr - data_range.address));
                if (!vad.in_heap_private(value)) continue;
                ++direct_checked;
                std::size_t stride = 0;
                std::vector<Address> actors;
                const int valid = validate_pointer_array(ctx, vad, value, count, stride, actors);
                if (valid < 0) continue;
                EntityCandidate c;
                c.kind = "static-array";
                c.count_addr = hit_addr; c.count_rva = hit_addr - ctx.base();
                c.ptr_slot = slot_addr; c.ptr_slot_rva = slot_addr - ctx.base();
                c.array_base = value; c.count_type = type_name; c.stride = stride; c.valid = valid; c.actors = std::move(actors);
                add_candidate(std::move(c));
            }
        }
    }

    // Root-object search: static pointer -> heap object containing (count, array pointer).
    std::size_t pointer_slots = 0, roots_tested = 0;
    for (std::size_t off = 0; off + 8 <= data.data.size(); off += 8) {
        const auto value = scout::load_le<std::uint64_t>(data.data.data() + off);
        if (!vad.in_heap_private(value)) continue;
        ++pointer_slots;
        if (roots_tested >= opts.root_limit) continue;
        ++roots_tested;
        std::vector<std::uint8_t> blob(0x200, 0);
        if (!ctx.driver.read_memory(value, blob.data(), blob.size(), nullptr, true)) continue;
        for (const bool is64 : {false, true}) {
            const auto blob_hits = scout::scan_values(blob.data(), blob.size(), 0,
                                                      is64 ? scout::ValueType::U64 : scout::ValueType::U32,
                                                      is64 ? 8 : 4, static_cast<double>(count), 0);
            for (const auto hit_off : blob_hits) {
                if (hit_off + (is64 ? 8 : 4) > blob.size()) continue;
                const std::int64_t base8 = static_cast<std::int64_t>(hit_off & ~Address(7));
                for (std::int64_t d = -0x80; d <= 0x80; d += 8) {
                    const std::int64_t p_signed = base8 + d;
                    if (p_signed < 0 || p_signed + 8 > static_cast<std::int64_t>(blob.size())) continue;
                    const std::size_t p_off = static_cast<std::size_t>(p_signed);
                    const auto ptr = scout::load_le<std::uint64_t>(blob.data() + p_off);
                    if (!vad.in_heap_private(ptr)) continue;
                    std::size_t stride = 0;
                    std::vector<Address> actors;
                    const int valid = validate_pointer_array(ctx, vad, ptr, count, stride, actors);
                    if (valid < 0) continue;
                    EntityCandidate c;
                    c.kind = "root-object";
                    c.root_rva = data_range.address + off - ctx.base();
                    c.object = value; c.count_offset = hit_off;
                    c.array_data_offset = p_off;
                    c.array_base = ptr; c.count_type = is64 ? "u64" : "u32";
                    c.stride = stride; c.valid = valid; c.actors = std::move(actors);
                    add_candidate(std::move(c));
                }
            }
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const EntityCandidate& a, const EntityCandidate& b) {
        if (a.valid != b.valid) return a.valid > b.valid;
        if (a.kind != b.kind) return a.kind == "root-object";
        return false;
    });
    if (candidates.size() > 24) candidates.resize(24);
    j["pointer_slots"] = pointer_slots;
    j["roots_tested"] = roots_tested;
    j["direct_slots_checked"] = direct_checked;
    Json arr = Json::array();
    for (const auto& c : candidates) arr.push_back(entity_candidate_json(c));
    j["candidates"] = arr;
    j["candidate_count"] = candidates.size();
    if (!candidates.empty()) {
        result.actors = candidates.front().actors;
        j["best_kind"] = candidates.front().kind;
        std::cout << "entity source: candidates=" << candidates.size() << " best=" << candidates.front().kind
                  << " valid=" << candidates.front().valid << " actors=" << result.actors.size() << "\n";
    } else {
        std::cout << "entity source: no candidates (count hits u32=" << hits32.size() << " u64=" << hits64.size()
                  << ", roots tested=" << roots_tested << ")\n";
    }
    result.json = std::move(j);
    return result;
}

Json run_position_phase(Context& ctx, const DiscoverOptions& opts, const std::vector<Address>& all_actors) {
    Json j;
    const std::size_t actor_count = std::min<std::size_t>(all_actors.size(), 4);
    if (actor_count == 0) {
        j["skipped"] = true;
        j["reason"] = "no actors from entity source";
        return j;
    }
    const std::vector<Address> actors(all_actors.begin(), all_actors.begin() + static_cast<std::ptrdiff_t>(actor_count));
    Json actor_json = Json::array();
    for (const auto a : actors) actor_json.push_back(scout::hex64(a));
    j["actors"] = actor_json;
    j["region_size"] = scout::hex64(opts.actor_size);

    auto capture = [&](const char* pass) {
        std::vector<std::vector<std::uint8_t>> out;
        std::size_t failures = 0;
        for (std::size_t idx = 0; idx < actors.size(); ++idx) {
            const auto r = read_range(ctx.driver, actors[idx], opts.actor_size, false);
            if (r.failed_bytes) ++failures;
            out.push_back(r.data);
            if (opts.save_bins) {
                std::filesystem::path p(opts.out);
                std::filesystem::path bin_dir = p.has_parent_path() ? p.parent_path() : std::filesystem::path("scout-out");
                std::filesystem::create_directories(bin_dir);
                std::ofstream f(bin_dir / (p.stem().string() + ".actor" + std::to_string(idx) + "." + pass + ".bin"), std::ios::binary);
                if (f) f.write(reinterpret_cast<const char*>(r.data.data()), static_cast<std::streamsize>(r.data.size()));
            }
        }
        j["failed_reads_" + std::string(pass)] = failures;
        return out;
    };

    std::cout << "Position stage: using " << actor_count << " actor(s):";
    for (const auto a : actors) std::cout << " " << scout::hex64(a);
    std::cout << "\n" << std::flush;
    prompt_enter("Stand still without moving. Press Enter to capture still sample A.");
    const auto still_a = capture("still_a");
    if (opts.timed > 0.0)
        wait_or_countdown("Stay still without moving (about " + fmt_num(opts.timed, 1) + " seconds)", opts.timed);
    else
        prompt_enter("Stay still for about 2 seconds, then press Enter to capture still sample B.");
    const auto still_b = capture("still_b");
    if (opts.timed > 0.0)
        wait_or_countdown("Walk forward for about " + fmt_num(opts.timed, 1) + " seconds, then stop", opts.timed);
    else
        prompt_enter("Walk forward for about 2 seconds, stop, then press Enter to capture movement sample.");
    const auto moved = capture("moved");
    if (opts.timed > 0.0)
        wait_or_countdown("Strafe left or right for about " + fmt_num(opts.timed, 1) + " seconds, then stop", opts.timed);
    else
        prompt_enter("Strafe left or right for about 2 seconds, stop, then press Enter to capture strafe sample.");
    const auto strafe = capture("strafe");

    struct Aggregate {
        int actors = 0, both = 0;
        double move_sum = 0, strafe_sum = 0;
        scout::Vec3Candidate sample;
    };
    std::map<std::pair<bool, std::size_t>, Aggregate> aggregates;
    for (std::size_t i = 0; i < actor_count; ++i) {
        if (still_a[i].size() != opts.actor_size || still_b[i].size() != still_a[i].size() ||
            moved[i].size() != still_a[i].size() || strafe[i].size() != still_a[i].size()) continue;
        for (const bool f64 : {false, true}) {
            const auto cands = scout::find_vec3_candidates(still_a[i].data(), still_b[i].data(), moved[i].data(),
                                                           strafe[i].data(), opts.actor_size, f64);
            for (const auto& c : cands) {
                if (!c.stable || !c.moved) continue;
                auto& agg = aggregates[{f64, c.offset}];
                ++agg.actors;
                agg.move_sum += c.move_delta;
                agg.strafe_sum += c.strafe_delta;
                if (c.strafe_changed) ++agg.both;
                agg.sample = c;
            }
        }
    }
    struct Row { bool f64; std::size_t offset; int actors; int both; double move_avg; double strafe_avg; scout::Vec3Candidate sample; };
    std::vector<Row> rows;
    for (const auto& [key, agg] : aggregates)
        rows.push_back({key.first, key.second, agg.actors, agg.both, agg.move_sum / agg.actors, agg.strafe_sum / agg.actors, agg.sample});
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.actors != b.actors) return a.actors > b.actors;
        if (a.both != b.both) return a.both > b.both;
        if (a.move_avg != b.move_avg) return a.move_avg > b.move_avg;
        if (a.f64 != b.f64) return !a.f64;
        return a.offset < b.offset;
    });
    const std::size_t limit = 40;
    Json arr = Json::array();
    for (std::size_t i = 0; i < rows.size() && i < limit; ++i) {
        const auto& r = rows[i];
        Json o;
        o["type"] = r.f64 ? "f64x3" : "f32x3";
        o["offset"] = scout::hex64(r.offset);
        o["actors_matched"] = r.actors;
        o["actors_tested"] = static_cast<int>(actor_count);
        o["strafe_changed_in"] = r.both;
        o["move_delta_avg"] = finite_number(r.move_avg);
        o["strafe_delta_avg"] = finite_number(r.strafe_avg);
        o["still"] = json_vec3(r.sample.still);
        o["moved"] = json_vec3(r.sample.moved_values);
        o["strafe"] = json_vec3(r.sample.strafe_values);
        o["changed_components"] = r.sample.changed_components;
        arr.push_back(o);
    }
    j["candidates"] = arr;
    j["candidate_count"] = rows.size();
    std::cout << "position: candidate entries=" << rows.size() << "\n";
    for (std::size_t i = 0; i < rows.size() && i < 12; ++i) {
        const auto& r = rows[i];
        std::cout << "  " << (r.f64 ? "f64x3" : "f32x3") << " +" << scout::hex64(r.offset)
                  << " actors=" << r.actors << "/" << actor_count << " strafe=" << r.both
                  << " move_delta=" << fmt_num(r.move_avg) << "\n";
    }
    return j;
}

Json default_profile_json(const Context& ctx) {
    Json j;
    j["schema_version"] = 1;
    j["adapter"] = "chained-records-v1";
    j["process"] = ctx.process;
    j["module"] = ctx.module;
    j["build"] = "unvalidated";
    j["source"] = "offset_scout discover draft; not validated on hardware";
    j["ready"] = false;
    j["fixture"] = false;
    j["camera"] = {{"root_rva", nullptr}, {"hops", Json::array()}, {"view_offset", nullptr}, {"projection_offset", nullptr}};
    j["world"] = {{"root_rva", nullptr}, {"hops", Json::array()}, {"array_data", nullptr}, {"array_count", nullptr},
                  {"array_storage", "pointers"}, {"array_stride", 8},
                  {"position", {{"pointer_offset", nullptr}, {"offset", nullptr}, {"type", "f64x3"}}}, {"health", nullptr}};
    j["coordinates"] = {{"head_height", 1.8}, {"up_axis", "Z"}};
    j["limits"] = {{"max_entities", 512}, {"max_scan", 4096}};
    return j;
}

void write_profile_draft(const Context& ctx, const DiscoverOptions& opts, const CameraSpec& cam, Json& report) {
    Json draft;
    if (!opts.profile.empty()) {
        std::ifstream f(opts.profile);
        if (!f) throw std::runtime_error("Cannot open base profile: " + opts.profile);
        draft = Json::parse(f);
    } else {
        draft = default_profile_json(ctx);
    }
    if (cam.available) {
        draft["camera"]["root_rva"] = scout::hex64(cam.root_rva);
        Json hops = Json::array();
        for (const auto h : cam.hops) hops.push_back(scout::hex64(h));
        draft["camera"]["hops"] = hops;
        draft["camera"]["view_offset"] = scout::hex64(cam.view_offset);
        draft["camera"]["projection_offset"] = scout::hex64(cam.projection_offset);
    }
    std::vector<std::string> notes;
    const auto& entity = report["entity_source"];
    if (entity.is_object() && entity.contains("candidates") && entity["candidates"].is_array()) {
        const Json* chosen = nullptr;
        for (const auto& c : entity["candidates"])
            if (c.is_object() && c.value("kind", "") == "root-object") { chosen = &c; break; }
        if (chosen) {
            draft["world"]["root_rva"] = (*chosen)["root_rva"];
            draft["world"]["hops"] = (*chosen).contains("root_hops") && (*chosen)["root_hops"].is_array()
                                         ? (*chosen)["root_hops"] : Json::array();
            draft["world"]["array_data"] = (*chosen)["array_data_offset"];
            draft["world"]["array_count"] = (*chosen)["count_offset"];
            draft["world"]["array_storage"] = "pointers";
            draft["world"]["array_stride"] = (*chosen)["stride"];
            notes.push_back("entity=root-object valid=" + std::to_string((*chosen).value("valid_entries", 0)));
        } else {
            std::string kinds;
            for (const auto& c : entity["candidates"])
                if (c.is_object()) kinds += (kinds.empty() ? "" : ",") + c.value("kind", "?");
            notes.push_back("entity=not-written (candidates: " + (kinds.empty() ? std::string("none") : kinds) +
                            "; chained-records-v1 needs a root-object candidate)");
        }
    } else {
        notes.push_back("entity=no-candidates");
    }
    const auto& position = report["position"];
    if (position.is_object() && position.contains("candidates") && position["candidates"].is_array() &&
        !position["candidates"].empty()) {
        const auto& top = position["candidates"][0];
        draft["world"]["position"]["offset"] = top["offset"];
        draft["world"]["position"]["type"] = top.value("type", "f64x3");
        draft["world"]["position"]["pointer_offset"] = nullptr;
        notes.push_back("position=" + top.value("type", "f64x3") + " offset=" + top.value("offset", "?") +
                        " actors=" + std::to_string(top.value("actors_matched", 0)) + "/" +
                        std::to_string(top.value("actors_tested", 0)));
    } else {
        notes.push_back("position=no-candidates");
    }
    draft["ready"] = false;
    std::string source = draft.value("source", std::string());
    if (!source.empty()) source += " | ";
    source += "offset_scout discover draft (not validated)";
    for (const auto& n : notes) source += "; " + n;
    draft["source"] = source;
    try {
        baseline::parse_profile(draft);
    } catch (const std::exception& e) {
        std::cout << "profile draft warning: " << e.what() << "\n";
    }
    const std::filesystem::path out(opts.write_profile);
    if (out.has_parent_path()) std::filesystem::create_directories(out.parent_path());
    std::ofstream f(out);
    if (!f) throw std::runtime_error("Cannot write profile draft: " + opts.write_profile);
    f << draft.dump(2) << "\n";
    report["profile_draft"] = opts.write_profile;
    report["profile_draft_notes"] = notes;
    std::cout << "profile draft written: " << opts.write_profile
              << " (ready=false; validate with 'verify " << opts.write_profile << "' before trusting it)\n";
}

int run_discover(Context& ctx, const std::vector<std::string>& t) {
    const auto opts = parse_discover_options(t);
    Json report;
    report["tool"] = "offset_scout 0.5.14 discover";
    report["pid"] = ctx.driver.pid();
    report["module_base"] = scout::hex64(ctx.base());
    report["image_size"] = scout::hex64(ctx.pe.image_size);
    if (!opts.profile.empty()) report["profile"] = opts.profile;

    CameraSpec cam;
    if (!opts.profile.empty()) {
        const auto profile = baseline::load_profile(opts.profile);
        if (profile.chained && profile.chained->camera.root_rva) {
            cam.available = true;
            cam.root_rva = profile.chained->camera.root_rva;
            cam.hops = profile.chained->camera.hops;
            cam.view_offset = profile.chained->view_offset;
            cam.projection_offset = profile.chained->projection_offset;
        }
    }
    if (opts.have_cli_camera) {
        cam.available = true;
        if (opts.camera_rva) cam.root_rva = opts.camera_rva;
        cam.hops = opts.hops;
        cam.view_offset = opts.view_offset;
        cam.projection_offset = opts.projection_offset;
    }
    cam.has_cam_pos = opts.have_cam_pos;
    cam.cam_pos_offset = opts.cam_pos_offset;

    auto record_error = [&](Json& section, const std::exception& e) {
        section["error"] = e.what();
        std::cerr << "discover: " << e.what() << "\n";
    };

    if (opts.skip_camera) report["camera"] = {{"skipped", true}, {"reason", "requested"}};
    else {
        try { report["camera"] = run_camera_phase(ctx, cam, opts.timed); }
        catch (const std::exception& e) { Json s; record_error(s, e); report["camera"] = std::move(s); }
    }
    if (opts.confirm && !opts.skip_camera)
        prompt_enter("Camera stage finished (see report). Press Enter to continue to entity source.");

    EntityResult entities;
    bool entities_ok = false;
    if (opts.skip_entities) report["entity_source"] = {{"skipped", true}, {"reason", "requested"}};
    else {
        try {
            entities = run_entity_phase(ctx, opts);
            entities_ok = true;
            report["entity_source"] = entities.json;
        } catch (const std::exception& e) { Json s; record_error(s, e); report["entity_source"] = std::move(s); }
    }
    if (opts.confirm && !opts.skip_entities)
        prompt_enter("Entity source stage finished (see report). Press Enter to continue to position stage.");

    if (opts.skip_position) report["position"] = {{"skipped", true}, {"reason", "requested"}};
    else if (!entities_ok || entities.actors.empty())
        report["position"] = {{"skipped", true}, {"reason", "no entity source actors"}};
    else {
        try { report["position"] = run_position_phase(ctx, opts, entities.actors); }
        catch (const std::exception& e) { Json s; record_error(s, e); report["position"] = std::move(s); }
    }

    const std::filesystem::path out(opts.out);
    if (out.has_parent_path()) std::filesystem::create_directories(out.parent_path());
    if (!opts.write_profile.empty()) {
        try { write_profile_draft(ctx, opts, cam, report); }
        catch (const std::exception& e) { record_error(report, e); }
    }
    std::ofstream f(out);
    if (!f) throw std::runtime_error("Cannot write report: " + opts.out);
    const std::string text = report.dump(2);
    f << text << "\n";
    std::cout << "report written: " << opts.out << " (" << text.size() << " bytes)\n";
    return 0;
}

int cmd_verify(Context& ctx, const std::vector<std::string>& t) {
    if (t.size() != 2) throw std::invalid_argument("Usage: verify <profile>");
    const auto profile = baseline::load_profile(t[1]);
    if (!profile.chained) throw std::runtime_error("verify supports chained-records-v1 profiles only");
    const auto& c = *profile.chained;
    const Address base = ctx.base();
    int failures = 0;
    std::cout << "verify profile=" << t[1] << " adapter=" << profile.adapter
              << " ready=" << (profile.ready ? "true" : "false") << "\n";

    // Camera chain and matrices.
    if (c.camera.root_rva == 0) {
        std::cout << "camera: unset (root_rva is null)\n";
    } else {
        Address object = 0;
        std::string error;
        if (!follow_profile_chain(ctx.driver, base + c.camera.root_rva, c.camera.hops, object, error)) {
            std::cout << "camera: FAIL " << error << "\n";
            ++failures;
        } else {
            std::array<std::uint8_t, 64> view{}, projection{};
            const bool view_ok = ctx.driver.read_memory(object + c.view_offset, view.data(), view.size());
            const bool proj_ok = ctx.driver.read_memory(object + c.projection_offset, projection.data(), projection.size());
            if (!view_ok || !proj_ok) {
                std::cout << "camera: FAIL object=" << scout::hex64(object) << " view=" << (view_ok ? "ok" : "failed")
                          << " projection=" << (proj_ok ? "ok" : "failed") << "\n";
                ++failures;
            } else {
                float v[16]{};
                bool view_finite = true, proj_finite = true;
                for (int i = 0; i < 16; ++i) {
                    std::memcpy(&v[i], view.data() + static_cast<std::size_t>(i) * 4, 4);
                    if (!std::isfinite(v[i])) view_finite = false;
                }
                for (int i = 0; i < 16; ++i) {
                    float x = 0;
                    std::memcpy(&x, projection.data() + static_cast<std::size_t>(i) * 4, 4);
                    if (!std::isfinite(x)) proj_finite = false;
                }
                const double ortho = view_finite ? scout::rotation_orthonormality_error(v) : 0.0;
                const double det = view_finite ? scout::rotation_determinant(v) : 0.0;
                const bool rigid = view_finite && ortho < 0.01 && std::fabs(det - 1.0) < 0.01;
                std::cout << "camera: " << (view_finite && proj_finite ? "ok" : "FAIL") << " object=" << scout::hex64(object)
                          << " view=64/64 projection=64/64 orthonormality_error=" << fmt_num(ortho, 6)
                          << " determinant=" << fmt_num(det, 6) << " rigid=" << (rigid ? "true" : "false") << "\n";
                if (!view_finite || !proj_finite) ++failures;
                else if (!rigid)
                    std::cout << "camera: warning view matrix is not a rigid rotation (check view_offset or pointer chain)\n";
            }
        }
    }

    // World entity source, first actor position and optional health.
    if (c.world.root_rva == 0) {
        std::cout << "world: unset (root_rva is null)\n";
    } else {
        Address object = 0;
        std::string error;
        if (!follow_profile_chain(ctx.driver, base + c.world.root_rva, c.world.hops, object, error)) {
            std::cout << "world: FAIL " << error << "\n";
            ++failures;
        } else {
            std::uint64_t data = 0;
            std::int32_t count = 0;
            const bool data_ok = ctx.driver.read_memory(object + c.array_data, &data, sizeof(data));
            const bool count_ok = ctx.driver.read_memory(object + c.array_count, &count, sizeof(count));
            if (!data_ok || !count_ok) {
                std::cout << "world: FAIL object=" << scout::hex64(object)
                          << " array_data=" << (data_ok ? "ok" : "failed")
                          << " array_count=" << (count_ok ? "ok" : "failed") << "\n";
                ++failures;
            } else {
                std::cout << "world: object=" << scout::hex64(object) << " array_base=" << scout::hex64(data)
                          << " count=" << count << " stride=" << scout::hex64(c.array_stride)
                          << " storage=" << (c.array_pointers ? "pointers" : "inline") << "\n";
                if (count < 0 || static_cast<unsigned>(count) > c.max_scan) {
                    std::cout << "world: FAIL count outside 0..max_scan (" << c.max_scan << ")\n";
                    ++failures;
                } else if (count == 0) {
                    std::cout << "world: empty entity list (count 0) - may be valid outside a match\n";
                } else {
                    const auto bytes = static_cast<std::uint64_t>(count) * c.array_stride;
                    std::vector<std::uint8_t> array(static_cast<std::size_t>(bytes), 0);
                    if (bytes == 0 || bytes > 0x100000 || !data ||
                        !ctx.driver.read_memory(data, array.data(), array.size())) {
                        std::cout << "world: FAIL entity array unreadable at " << scout::hex64(data)
                                  << " bytes=" << scout::hex64(bytes) << "\n";
                        ++failures;
                    } else {
                        std::size_t valid = 0;
                        Address first_actor = 0;
                        if (c.array_pointers) {
                            for (int i = 0; i < count; ++i) {
                                const auto v = scout::load_le<std::uint64_t>(
                                    array.data() + static_cast<std::size_t>(i) * c.array_stride);
                                if (scout::looks_like_pointer(v)) {
                                    ++valid;
                                    if (!first_actor) first_actor = v;
                                }
                            }
                        } else {
                            valid = static_cast<std::size_t>(count);
                            first_actor = data;
                        }
                        std::cout << "world: valid_entries=" << valid << "/" << count << "\n";
                        if (valid == 0) {
                            std::cout << "world: FAIL no plausible actor entries\n";
                            ++failures;
                        } else {
                            auto read_component = [&](const std::optional<std::uint64_t>& ptr_off, Address actor,
                                                      Address& component) {
                                component = actor;
                                if (!ptr_off) return true;
                                std::uint64_t v = 0;
                                if (!ctx.driver.read_memory(actor + *ptr_off, &v, sizeof(v)) ||
                                    !scout::looks_like_pointer(v)) return false;
                                component = v;
                                return true;
                            };
                            Address position_base = 0;
                            if (!read_component(c.position.pointer_offset, first_actor, position_base)) {
                                std::cout << "world: FAIL position pointer_offset read at actor "
                                          << scout::hex64(first_actor) << "\n";
                                ++failures;
                            } else {
                                const std::size_t psize = baseline::field_size(c.position.type);
                                std::vector<std::uint8_t> pbytes(psize, 0);
                                if (!ctx.driver.read_memory(position_base + c.position.offset, pbytes.data(),
                                                            pbytes.size())) {
                                    std::cout << "world: FAIL position read at " << scout::hex64(position_base + c.position.offset)
                                              << "\n";
                                    ++failures;
                                } else {
                                    const bool f32 = c.position.type == baseline::FieldType::Vec3F32;
                                    double x = 0, y = 0, z = 0;
                                    if (f32) {
                                        x = scout::load_le<float>(pbytes.data());
                                        y = scout::load_le<float>(pbytes.data() + 4);
                                        z = scout::load_le<float>(pbytes.data() + 8);
                                    } else {
                                        x = scout::load_le<double>(pbytes.data());
                                        y = scout::load_le<double>(pbytes.data() + 8);
                                        z = scout::load_le<double>(pbytes.data() + 16);
                                    }
                                    const bool finite = std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
                                    std::cout << "world: position=" << (finite ? "ok" : "FAIL")
                                              << " actor=" << scout::hex64(first_actor)
                                              << " value=" << typed_text(pbytes.data(), f32 ? "vec3f32" : "vec3f64")
                                              << "\n";
                                    if (!finite) ++failures;
                                }
                            }
                            if (c.health) {
                                const auto& h = *c.health;
                                Address health_base = 0;
                                if (!read_component(h.pointer_offset, first_actor, health_base)) {
                                    std::cout << "world: health FAIL pointer_offset read\n";
                                    ++failures;
                                } else {
                                    const std::size_t hsize = baseline::field_size(h.type);
                                    std::vector<std::uint8_t> hbytes(hsize, 0);
                                    if (!ctx.driver.read_memory(health_base + h.offset, hbytes.data(), hbytes.size())) {
                                        std::cout << "world: health FAIL read at "
                                                  << scout::hex64(health_base + h.offset) << "\n";
                                        ++failures;
                                    } else {
                                        const bool is_f32 = h.type == baseline::FieldType::F32;
                                        const std::string htype = is_f32 ? "f32" : "f64";
                                        const double hv = is_f32 ? static_cast<double>(scout::load_le<float>(hbytes.data()))
                                                                 : scout::load_le<double>(hbytes.data());
                                        std::cout << "world: health=" << (std::isfinite(hv) ? "ok" : "FAIL")
                                                  << " value=" << typed_text(hbytes.data(), htype) << "\n";
                                        if (!std::isfinite(hv)) ++failures;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    std::cout << (failures ? "verify: FAILED" : "verify: OK") << " failures=" << failures << "\n";
    return failures ? 1 : 0;
}

std::vector<std::uint8_t> load_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open " + path);
    file.seekg(0, std::ios::end);
    const auto size = file.tellg();
    if (size < 0 || size > 512ll * 1024 * 1024) throw std::runtime_error("Bad file size: " + path);
    file.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (!data.empty() && !file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        throw std::runtime_error("Cannot read " + path);
    return data;
}

int cmd_diff(const std::vector<std::string>& t) {
    if (t.size() < 3 || t.size() > 6)
        throw std::invalid_argument("Usage: diff <a.bin> <b.bin> [width=8] [align=4] [max=200]");
    const auto a = load_file(t[1]);
    const auto b = load_file(t[2]);
    if (a.size() != b.size()) throw std::runtime_error("Snapshots differ in size");
    const std::size_t width = t.size() > 3 ? static_cast<std::size_t>(scout::parse_u64(t[3])) : 8;
    const std::size_t align = t.size() > 4 ? static_cast<std::size_t>(scout::parse_u64(t[4])) : 4;
    const std::size_t max = t.size() > 5 ? static_cast<std::size_t>(scout::parse_u64(t[5])) : 200;
    const auto offsets = scout::scan_changed(a.data(), b.data(), a.size(), width, align);
    std::cout << "diff size=" << scout::hex64(a.size()) << " width=" << width << " align=" << align
              << " changed=" << offsets.size() << "\n";
    for (std::size_t i = 0; i < offsets.size() && i < max; ++i) {
        const std::size_t o = static_cast<std::size_t>(offsets[i]);
        std::cout << "+" << scout::hex64(o);
        if (width == 8) {
            std::cout << " f64 " << scout::format_double(scout::load_le<double>(a.data() + o)) << " -> "
                      << scout::format_double(scout::load_le<double>(b.data() + o))
                      << " | f32 " << scout::format_float(scout::load_le<float>(a.data() + o)) << " -> "
                      << scout::format_float(scout::load_le<float>(b.data() + o))
                      << "/" << scout::format_float(scout::load_le<float>(a.data() + o + 4)) << " -> "
                      << scout::format_float(scout::load_le<float>(b.data() + o + 4));
        } else if (width == 4) {
            std::cout << " f32 " << scout::format_float(scout::load_le<float>(a.data() + o)) << " -> "
                      << scout::format_float(scout::load_le<float>(b.data() + o))
                      << " | u32 " << scout::load_le<std::uint32_t>(a.data() + o) << " -> "
                      << scout::load_le<std::uint32_t>(b.data() + o);
        } else if (width == 1) {
            std::cout << " u8 " << static_cast<unsigned>(a[o]) << " -> " << static_cast<unsigned>(b[o]);
        } else {
            std::cout << " bytes";
            for (std::size_t k = 0; k < width && o + k < a.size(); ++k)
                std::cout << " " << std::hex << static_cast<unsigned>(a[o + k]) << "->" << static_cast<unsigned>(b[o + k]) << std::dec;
        }
        std::cout << "\n";
    }
    if (offsets.size() > max) std::cout << "  ... " << (offsets.size() - max) << " more changes not shown\n";
    return 0;
}

void print_usage() {
    std::cout <<
        "offset_scout 0.5.14 - read-only MemProcFS offset discovery\n"
        "Usage:\n"
        "  offset_scout.exe session <runtime> <process> <module> [script-file]\n"
        "      Read commands (one per line) from script-file or stdin until 'quit'.\n"
        "      Avoids re-initializing MemProcFS for every command. Single-shot forms:\n"
        "  offset_scout.exe discover <runtime> <process> <module> [--profile file] [options]\n"
        "      Guided camera/entity/position discovery wizard with prompt pauses.\n"
        "      Options: --camera-rva --hops a,b --view --proj --cam-pos --count N\n"
        "               --actor-size --root-limit --out file --save-bins\n"
        "               --timed SEC --confirm --write-profile file\n"
        "               --skip-camera --skip-entities --skip-position\n"
        "  offset_scout.exe verify <runtime> <process> <module> <profile>\n"
        "      Resolve a chained-records-v1 profile's camera/world chains and test-read fields.\n"
        "  offset_scout.exe info <runtime> <process> <module>\n"
        "  offset_scout.exe regions <runtime> <process> <module> [all|heap|private|image|stack]\n"
        "  offset_scout.exe chain <runtime> <process> <module> <addr> <hops|-> [field=0] [type=u64]\n"
        "  offset_scout.exe watch <runtime> <process> <module> <addr> <hops|-> [field=0] [type=u64] [count=10] [interval_ms=250]\n"
        "  offset_scout.exe strings <runtime> <process> <module> <addr> <size> [min_len=4]\n"
        "  offset_scout.exe dump <runtime> <process> <module> <addr> [size=0x100] [--save file]\n"
        "  offset_scout.exe dumpmodule <runtime> <process> <module> <out-file>\n"
        "      Flat module image (RVA == file offset) for offline static analysis; read-only.\n"
        "  offset_scout.exe scan <runtime> <process> <module> <range> <type> <value> [tolerance=0]\n"
        "  offset_scout.exe ptrscan <runtime> <process> <module> <range> <lo> <hi> [align=8]\n"
        "  offset_scout.exe findptr <runtime> <process> <module> <range> <target> [max_delta=0x1000] [max_hits=256]\n"
        "  offset_scout.exe diff <a.bin> <b.bin> [width=8] [align=4] [max=200]\n"
        "Session command forms omit <runtime> <process> <module>:\n"
        "  info | regions [filter] | chain <addr> <hops|-> [field] [type] | dump <addr> [size] [--save file]\n"
        "  dumpmodule <out-file> | watch <addr> <hops|-> [field] [type] [count] [interval_ms] | strings <addr> <size> [min_len]\n"
        "  scan <range> <type> <value> [tol] | ptrscan <range> <lo> <hi> | findptr <range> <target> [delta]\n"
        "  verify <profile> | prompt <text> | diff <a.bin> <b.bin> [width] [align] [max] | help | quit\n"
        "Chain syntax: with hops, read pointer at <addr>, then for each hop read pointer at\n"
        "  object+hop; final field is added once. With '-', <addr> is used directly.\n"
        "Address/hop/field syntax: 0x... absolute, rva:0x..., +0x... (module-relative).\n"
        "Types: u8 u16 u32 u64 f32 f64 ptr vec3f32 vec3f64 mat4f32 bytes:N.\n"
        "Ranges: image | data | rdata | heaps | private | rva:START:SIZE | abs:START:SIZE.\n"
        "All commands are read-only; nothing is written to the target process.\n";
}

int dispatch(Context* ctx, const std::vector<std::string>& t) {
    if (t.empty()) return 0;
    const auto& c = t[0];
    if (c == "diff") return cmd_diff(t);
    if (c == "help" || c == "--help" || c == "-h") { print_usage(); return 0; }
    if (!ctx) throw std::invalid_argument("Command requires a live MemProcFS session");
    if (c == "discover") return run_discover(*ctx, t);
    if (c == "verify") return cmd_verify(*ctx, t);
    if (c == "info") return cmd_info(*ctx, t);
    if (c == "regions") return cmd_regions(*ctx, t);
    if (c == "chain") return cmd_chain(*ctx, t);
    if (c == "watch") return cmd_watch(*ctx, t);
    if (c == "strings") return cmd_strings(*ctx, t);
    if (c == "dump") return cmd_dump(*ctx, t);
    if (c == "dumpmodule") return cmd_dumpmodule(*ctx, t);
    if (c == "scan") return cmd_scan(*ctx, t);
    if (c == "ptrscan") return cmd_ptrscan(*ctx, t);
    if (c == "findptr") return cmd_findptr(*ctx, t);
    throw std::invalid_argument("Unknown command: " + c + " (use 'help')");
}

int run_session(const std::string& runtime, const std::string& process, const std::string& module,
                const std::string& script) {
    Context ctx(runtime, process, module);
    std::ifstream script_file;
    std::istream* input = &std::cin;
    if (!script.empty()) {
        script_file.open(script);
        if (!script_file) throw std::runtime_error("Cannot open script file: " + script);
        input = &script_file;
    }
    std::cout << "session started: pid=" << ctx.driver.pid() << " module_base=" << scout::hex64(ctx.base())
              << " image_size=" << scout::hex64(ctx.pe.image_size) << "\n";
    std::size_t line_no = 0, errors = 0, commands = 0;
    std::string line;
    while (true) {
        if (script.empty()) std::cout << "scout> " << std::flush;
        if (!std::getline(*input, line)) break;
        ++line_no;
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos) continue;
        line = line.substr(start);
        if (line[0] == '#' || line[0] == ';') continue;
        std::cout << "> " << line << "\n";
        std::vector<std::string> tokens;
        try {
            tokens = tokenize(line);
            if (tokens.empty()) continue;
            if (tokens[0] == "quit" || tokens[0] == "exit") break;
            if (tokens[0] == "session" || tokens[0] == "batch")
                throw std::invalid_argument("Already inside a session");
            if (tokens[0] == "prompt") {
                std::string message;
                for (std::size_t k = 1; k < tokens.size(); ++k) {
                    if (k > 1) message += ' ';
                    message += tokens[k];
                }
                prompt_enter(message.empty() ? "Press Enter to continue." : message);
                continue;
            }
            dispatch(&ctx, tokens);
            ++commands;
        } catch (const std::exception& e) {
            std::cerr << "error: " << e.what() << "\n";
            ++errors;
        }
    }
    std::cout << "session ended: commands=" << commands << " errors=" << errors << " lines=" << line_no << "\n";
    return errors ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) args.emplace_back(argv[i]);
    if (argc < 2) { print_usage(); return 2; }
    const std::string& command = args[1];
    try {
        if (command == "help" || command == "--help" || command == "-h") { print_usage(); return 0; }
        if (command == "diff") return dispatch(nullptr, std::vector<std::string>(args.begin() + 1, args.end()));
        if (command == "session" || command == "batch") {
            if (argc != 5 && argc != 6) {
                std::cerr << "Usage: offset_scout.exe session <runtime> <process> <module> [script-file]\n";
                return 2;
            }
            return run_session(args[2], args[3], args[4], argc == 6 ? args[5] : "");
        }
        const bool live_command = command == "discover" || command == "verify" || command == "info" ||
                                  command == "regions" || command == "chain" || command == "watch" ||
                                  command == "strings" || command == "dump" || command == "dumpmodule" ||
                                  command == "scan" || command == "ptrscan" || command == "findptr";
        if (!live_command) { print_usage(); return 2; }
        if (argc < 5) {
            std::cerr << "Usage: offset_scout.exe " << command
                      << " <runtime> <process> <module> ... (use help for details)\n";
            return 2;
        }
        Context ctx(args[2], args[3], args[4]);
        std::vector<std::string> tokens;
        tokens.push_back(command);
        for (int i = 5; i < argc; ++i) tokens.push_back(args[i]);
        return dispatch(&ctx, tokens);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}

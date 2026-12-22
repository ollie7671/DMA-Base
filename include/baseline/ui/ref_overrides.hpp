#pragma once
// Editable mirror of ref's 2,869 Marathon.ini settings: a validated key -> value override store
// persisted to ref-overrides.json.  Only keys present in ref_settings_catalog.hpp are accepted;
// an empty value removes the override.  The store is the single place GojiWare records ref setting
// overrides so future ports can bind their behaviour to it without changing the config schema.
#include "baseline/diagnostics/files.hpp"
#include "baseline/ui/ref_settings_catalog.hpp"
#include <map>
#include <string>

namespace baseline::ui {

class REFOverrides {
public:
    std::map<std::string, std::string> values; // ref key -> override value

    static const x8cfg::Entry *find(const std::string &key) {
        for (std::size_t i = 0; i < x8cfg::entry_count; ++i)
            if (key == x8cfg::entries[i].key) return &x8cfg::entries[i];
        return nullptr;
    }
    // Set an override; empty value clears it.  Returns false when the key is not in the catalog
    // or the value is too long (> 400 chars).
    bool set(const std::string &key, const std::string &value) {
        if (!find(key)) return false;
        if (value.empty()) { values.erase(key); return true; }
        if (value.size() > 400 || value.find('\0') != std::string::npos) return false;
        values[key] = value;
        return true;
    }
    bool erase(const std::string &key) { return values.erase(key) > 0; }
    bool overridden(const std::string &key) const { return values.count(key) != 0; }
    // Effective value: the override when present, otherwise the ref ini default ("" for unknown keys).
    std::string get(const std::string &key) const {
        const auto it = values.find(key);
        if (it != values.end()) return it->second;
        const auto *e = find(key);
        return e ? std::string(e->def) : std::string{};
    }
    void load(const diagnostics::Json &j) {
        values.clear();
        if (!j.is_object()) return;
        for (const auto &kv : j.items()) {
            if (!kv.value().is_string()) continue;
            const std::string v = kv.value().get<std::string>();
            if (find(kv.key()) && v.size() <= 400) values[kv.key()] = v;
        }
    }
    diagnostics::Json save() const {
        diagnostics::Json j = diagnostics::Json::object();
        for (const auto &kv : values) j[kv.first] = kv.second;
        return j;
    }
};

} // namespace baseline::ui

#pragma once
// Flash that lives in memory. Set flashBroken to make every write fail.
#include "Arduino.h"

inline bool flashBroken = false;

struct Preferences {
    std::map<std::string, std::vector<uint8_t>> m;
    void begin(const char*, bool) {}
    size_t putBytes(const char* k, const void* d, size_t n) {
        if (flashBroken) return 0;
        const uint8_t* p = static_cast<const uint8_t*>(d);
        m[k].assign(p, p + n);
        return n;
    }
    size_t getBytes(const char* k, void* d, size_t n) {
        if (!m.count(k) || m[k].size() > n) return 0;
        memcpy(d, m[k].data(), m[k].size());
        return m[k].size();
    }
    size_t putULong64(const char* k, uint64_t v) { return putBytes(k, &v, 8); }
    uint64_t getULong64(const char* k, uint64_t fallback) {
        getBytes(k, &fallback, 8);
        return fallback;
    }
    void remove(const char* k) { m.erase(k); }
};

#pragma once
// The people this unit can talk to: their public key, and the nickname we gave them.
#include <cstring>

#include "message.h"

constexpr size_t kMaxContacts = 16;
constexpr size_t kNameLen     = 12;

// The last four digits of the Meshtastic node number, as Meshtastic itself shows it.
inline std::string unitName(uint32_t node) {
    const uint8_t end[] = {uint8_t(node >> 8), uint8_t(node)};
    return "Unit " + toHex(end, 2);
}

struct Contacts {  // saved to flash as it is
    struct Entry {
        uint32_t node;  // Meshtastic node number: where to send
        uint8_t pub[32];
        char name[kNameLen + 1];  // empty until the user names it
    };
    uint8_t count = 0;
    Entry list[kMaxContacts] = {};

    uint32_t node(int i) const { return list[i].node; }

    Key pub(int i) const {
        Key k;
        memcpy(k.data(), list[i].pub, k.size());
        return k;
    }

    int find(const Key& k) const {
        for (int i = 0; i < count; i++) {
            if (!memcmp(list[i].pub, k.data(), k.size())) return i;
        }
        return -1;
    }

    // The contact's row, or -1 if full. A known unit with a new key keeps its row and nickname.
    int add(uint32_t n, const Key& k) {
        int i = find(k);
        for (int j = 0; i < 0 && j < count; j++) {
            if (node(j) == n) i = j;
        }
        if (i < 0) {
            if (count >= kMaxContacts) return -1;
            i       = count++;
            list[i] = {};
        }
        list[i].node = n;
        memcpy(list[i].pub, k.data(), k.size());
        return i;
    }

    void rename(int i, const std::string& name) {
        memset(list[i].name, 0, sizeof(list[i].name));
        memcpy(list[i].name, name.data(), name.size() < kNameLen ? name.size() : kNameLen);
    }

    void remove(int i) {
        memmove(&list[i], &list[i + 1], (count - i - 1) * sizeof(Entry));
        count--;
    }

    std::string label(int i) const { return list[i].name[0] ? std::string(list[i].name) : unitName(node(i)); }
};

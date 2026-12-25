#pragma once
// Keys, encryption and packet layout.
// No hardware or Meshtastic in here, so test/run.sh can check it on a computer.
//
// Every unit has its own X25519 key pair. Two units work out the same secret from one's
// private key and the other's public key, so nobody else can read what passes between them.
// Meshtastic carries these packets, and encrypts them a second time on the way.
//
// Message:  type (1) | nonce (12) | ciphertext (13-181) | GCM tag (16)
// Nonce:    sender ID (6) | message counter (6, big-endian)
// Encrypted: GNSS time (4) | lat (4) | lon (4) | text (1-169)
// Scan/Here: type (1) | public key (32), not secret
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

constexpr size_t kIdLen     = 6;
constexpr size_t kNonceLen  = 12;
constexpr size_t kTagLen    = 16;
constexpr size_t kMaxPacket = 210;  // leaves room for Meshtastic's own wrapping
constexpr size_t kHeadLen   = 1 + kNonceLen;  // type and nonce, in the clear
constexpr size_t kBodyLen   = 12;             // everything encrypted apart from the text
constexpr size_t kMaxText   = kMaxPacket - kHeadLen - kBodyLen - kTagLen;
constexpr size_t kHelloLen  = 1 + 32;

enum PacketType : uint8_t { kMessage = 1, kScan = 2, kHere = 3 };  // Here answers a Scan

using Key      = std::array<uint8_t, 32>;
using SenderId = std::array<uint8_t, kIdLen>;
using Packet   = std::vector<uint8_t>;
using Rng      = int (*)(void*, unsigned char*, size_t);  // the shape Mbed TLS asks for

struct Identity {
    Key secret{};
    Key pub{};
};

struct PairKeys {
    Key send{};
    Key receive{};
};

bool makeIdentity(const Key& random, Identity& id, Rng rng);
bool pairKeys(const Identity& me, const Key& theirPub, PairKeys& keys, Rng rng);
SenderId idOf(const Key& pub);
std::string safetyCode(const Key& a, const Key& b);  // the same whichever way round

// Where and when, from GNSS. Supporting evidence only: the message counter is what stops replays.
struct Fix {
    uint32_t time = 0;  // Unix seconds UTC, 0 = no fix
    int32_t latE7 = 0;  // degrees x 10,000,000
    int32_t lonE7 = 0;
};

struct Message {
    Fix fix;
    std::string text;
};

struct Opened : Message {
    uint64_t counter = 0;
};

// Both return false on any failure and leave no plaintext behind.
bool seal(const Key& key, const SenderId& sender, uint64_t counter, const Message& message, Packet& packet);
bool unseal(const Key& key, const Packet& packet, Opened& out);

Packet hello(PacketType type, const Key& pub);
bool readHello(const Packet& packet, PacketType& type, Key& pub);

std::string toHex(const uint8_t* data, size_t len);
std::string screenHex(const Packet& packet);  // ciphertext + tag

// Remembers the highest counter seen from each sender, so an old packet
// recorded off the air cannot be played back later.
struct ReplayGuard {
    enum Result : uint8_t { Fresh, Replayed, Full, Unsaved };  // Unsaved: see storage.cpp
    struct Peer {
        uint8_t id[kIdLen];
        uint8_t used;
        uint8_t pad;
        uint64_t counter;
    };
    Peer peers[48] = {};

    Result accept(const SenderId& sender, uint64_t counter);
};

std::string fixText(const Fix& fix);  // "13:36:22Z 50.8521 -1.1790", or "no GNSS fix"

// Seconds between a message's GNSS time and ours, or 0 if either has no fix.
int32_t fixAge(const Fix& sent, const Fix& now);

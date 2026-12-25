#include "message.h"

#include <mbedtls/ecp.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

// Authenticated with every message, so another packet format can never be mistaken for this one.
static const uint8_t kAad[] = {'V', 'u', 'n', 'd', 'u', '_', 'M', 'o', 'r', 's', 'e', '3'};

// X25519: our secret scalar times a point. No point means the base point, giving our public key.
static bool x25519(const Key& scalar, const Key* point, Key& out, Rng rng) {
    mbedtls_ecp_group group;
    mbedtls_ecp_point p, r;
    mbedtls_mpi d;
    mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point_init(&p);
    mbedtls_ecp_point_init(&r);
    mbedtls_mpi_init(&d);
    size_t len = 0;
    int err    = mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_CURVE25519);
    if (!err) err = mbedtls_mpi_read_binary_le(&d, scalar.data(), scalar.size());
    if (!err && point) err = mbedtls_ecp_point_read_binary(&group, &p, point->data(), point->size());
    if (!err) err = mbedtls_ecp_mul(&group, &r, &d, point ? &p : &group.G, rng, nullptr);
    if (!err) err = mbedtls_ecp_point_write_binary(&group, &r, MBEDTLS_ECP_PF_UNCOMPRESSED, &len, out.data(), out.size());
    mbedtls_mpi_free(&d);
    mbedtls_ecp_point_free(&r);
    mbedtls_ecp_point_free(&p);
    mbedtls_ecp_group_free(&group);
    return !err && len == out.size();
}

static Key hash(const char* label, const Key& a, const Key& b, const Key* c = nullptr) {
    std::vector<uint8_t> in(label, label + strlen(label));
    in.insert(in.end(), a.begin(), a.end());
    in.insert(in.end(), b.begin(), b.end());
    if (c) in.insert(in.end(), c->begin(), c->end());
    Key out;
    mbedtls_sha256(in.data(), in.size(), out.data(), 0);
    return out;
}

bool makeIdentity(const Key& random, Identity& id, Rng rng) {
    id.secret = random;
    id.secret[0] &= 248;  // as RFC 7748 requires
    id.secret[31] &= 127;
    id.secret[31] |= 64;
    return x25519(id.secret, nullptr, id.pub, rng);
}

bool pairKeys(const Identity& me, const Key& theirPub, PairKeys& keys, Rng rng) {
    Key shared;
    // An all-zero result means a bogus public key that would give anyone the secret.
    if (!x25519(me.secret, &theirPub, shared, rng) || shared == Key{}) return false;
    // One key for each direction.
    keys.send    = hash("Vundu_Morse3 key", shared, me.pub, &theirPub);
    keys.receive = hash("Vundu_Morse3 key", shared, theirPub, &me.pub);
    return true;
}

SenderId idOf(const Key& pub) {
    uint8_t h[32];
    mbedtls_sha256(pub.data(), pub.size(), h, 0);
    SenderId id;
    std::copy_n(h, id.size(), id.begin());
    return id;
}

std::string safetyCode(const Key& a, const Key& b) {
    const Key h   = hash("Vundu_Morse3 code", std::min(a, b), std::max(a, b));
    std::string s = toHex(h.data(), 8);  // 64 bits: too long to forge a matching pair of keys cheaply
    for (int at : {12, 8, 4}) s.insert(at, " ");
    return s;
}

static void put32(uint8_t* at, uint32_t v) {
    for (int i = 0; i < 4; i++) at[i] = v >> (8 * (3 - i));
}

static uint32_t get32(const uint8_t* at) {
    return uint32_t(at[0]) << 24 | uint32_t(at[1]) << 16 | uint32_t(at[2]) << 8 | at[3];
}

bool seal(const Key& key, const SenderId& sender, uint64_t counter, const Message& message, Packet& packet) {
    packet.clear();
    const std::string& text = message.text;
    if (text.empty() || text.size() > kMaxText || counter == 0 || counter >> 48) return false;

    Packet body(kBodyLen);
    put32(&body[0], message.fix.time);
    put32(&body[4], message.fix.latE7);
    put32(&body[8], message.fix.lonE7);
    body.insert(body.end(), text.begin(), text.end());

    Packet p(kHeadLen + body.size() + kTagLen);
    p[0] = kMessage;
    std::copy(sender.begin(), sender.end(), p.begin() + 1);
    for (size_t i = 0; i < 6; i++) p[1 + kIdLen + i] = counter >> (8 * (5 - i));

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int err = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key.data(), 256);
    if (!err) {
        err = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, body.size(), &p[1], kNonceLen, kAad, sizeof(kAad),
                                        body.data(), &p[kHeadLen], kTagLen, &p[kHeadLen + body.size()]);
    }
    mbedtls_gcm_free(&gcm);
    if (err) return false;
    packet.swap(p);
    return true;
}

bool unseal(const Key& key, const Packet& packet, Opened& out) {
    out = {};
    if (packet.size() <= kHeadLen + kBodyLen + kTagLen || packet.size() > kMaxPacket || packet[0] != kMessage) return false;

    const size_t len = packet.size() - kHeadLen - kTagLen;
    Packet body(len);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int err = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key.data(), 256);
    if (!err) {
        err = mbedtls_gcm_auth_decrypt(&gcm, len, &packet[1], kNonceLen, kAad, sizeof(kAad), &packet[kHeadLen + len],
                                       kTagLen, &packet[kHeadLen], body.data());
    }
    mbedtls_gcm_free(&gcm);
    if (err) return false;

    for (size_t i = 0; i < 6; i++) out.counter = (out.counter << 8) | packet[1 + kIdLen + i];
    out.fix.time  = get32(&body[0]);
    out.fix.latE7 = get32(&body[4]);
    out.fix.lonE7 = get32(&body[8]);
    out.text.assign(body.begin() + kBodyLen, body.end());
    return true;
}

Packet hello(PacketType type, const Key& pub) {
    Packet p{type};
    p.insert(p.end(), pub.begin(), pub.end());
    return p;
}

bool readHello(const Packet& packet, PacketType& type, Key& pub) {
    if (packet.size() != kHelloLen || (packet[0] != kScan && packet[0] != kHere)) return false;
    type = static_cast<PacketType>(packet[0]);
    std::copy_n(packet.begin() + 1, pub.size(), pub.begin());
    return true;
}

std::string toHex(const uint8_t* data, size_t len) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string s;
    s.reserve(len * 2);
    for (size_t i = 0; i < len; i++) {
        s += kHex[data[i] >> 4];
        s += kHex[data[i] & 15];
    }
    return s;
}

std::string screenHex(const Packet& packet) {
    return packet.size() > kHeadLen ? toHex(packet.data() + kHeadLen, packet.size() - kHeadLen) : "";
}

ReplayGuard::Result ReplayGuard::accept(const SenderId& sender, uint64_t counter) {
    Peer* unused = nullptr;
    for (Peer& p : peers) {
        if (!p.used) {
            if (!unused) unused = &p;
        } else if (!memcmp(p.id, sender.data(), kIdLen)) {
            if (counter <= p.counter) return Replayed;
            p.counter = counter;
            return Fresh;
        }
    }
    // Forgetting an old sender would let its messages be replayed, so refuse instead.
    if (!unused) return Full;
    memcpy(unused->id, sender.data(), kIdLen);
    unused->used    = 1;
    unused->counter = counter;
    return Fresh;
}

std::string fixText(const Fix& fix) {
    if (!fix.time) return "no GNSS fix";
    const uint32_t t = fix.time % 86400;
    char out[48];
    snprintf(out, sizeof(out), "%02u:%02u:%02uZ %.4f %.4f", unsigned(t / 3600), unsigned(t / 60 % 60), unsigned(t % 60),
             fix.latE7 / 1e7, fix.lonE7 / 1e7);
    return out;
}

int32_t fixAge(const Fix& sent, const Fix& now) {
    return sent.time && now.time ? static_cast<int32_t>(now.time - sent.time) : 0;
}

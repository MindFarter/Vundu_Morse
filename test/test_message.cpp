// Checks the encryption, packets, Morse, replay guard and airtime limit on a computer.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "contacts.h"
#include "message.h"
#include "morse.h"

static int testRng(void*, unsigned char* out, size_t len) {
    while (len--) *out++ = rand();
    return 0;
}

static Key unhex(const char* hex) {
    Key k;
    for (size_t i = 0; i < k.size(); i++) k[i] = std::stoi(std::string(hex + 2 * i, 2), nullptr, 16);
    return k;
}

int main() {
    // X25519 against the published example in RFC 7748.
    Identity alice, bob, eve;
    assert(makeIdentity(unhex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a"), alice, testRng));
    assert(makeIdentity(unhex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb"), bob, testRng));
    assert(alice.pub == unhex("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a"));
    assert(bob.pub == unhex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f"));
    Key e{};
    e[1] = 9;
    assert(makeIdentity(e, eve, testRng));

    // Alice and Bob reach the same keys. Eve, who knows both public keys, does not.
    PairKeys ka, kb, spy1, spy2;
    assert(pairKeys(alice, bob.pub, ka, testRng) && pairKeys(bob, alice.pub, kb, testRng));
    assert(ka.send == kb.receive && ka.receive == kb.send && ka.send != ka.receive);
    assert(pairKeys(eve, alice.pub, spy1, testRng) && pairKeys(eve, bob.pub, spy2, testRng));
    assert(!pairKeys(alice, Key{}, spy1, testRng));  // a bogus public key
    assert(safetyCode(alice.pub, bob.pub) == safetyCode(bob.pub, alice.pub));
    assert(safetyCode(alice.pub, bob.pub) != safetyCode(alice.pub, eve.pub));
    assert(safetyCode(alice.pub, bob.pub).size() == 19);

    const SenderId id = idOf(alice.pub);
    Packet p;
    Opened o;
    const Message sent{{1798205782, 508521000, -11790000}, "HELLO"};
    assert(seal(ka.send, id, 258, sent, p) && p[0] == kMessage && screenHex(p).size() == (12 + 5 + 16) * 2);
    assert(unseal(kb.receive, p, o));
    assert(o.text == "HELLO" && o.counter == 258);
    assert(o.fix.time == 1798205782 && o.fix.latE7 == 508521000 && o.fix.lonE7 == -11790000);
    PairKeys evesGuess;
    assert(pairKeys(eve, alice.pub, evesGuess, testRng) && !unseal(evesGuess.receive, p, o));
    assert(!unseal(kb.send, p, o));  // the other direction's key

    // Changing any single bit, anywhere in the packet, must be caught.
    for (size_t i = 0; i < p.size() * 8; i++) {
        Packet bad = p;
        bad[i / 8] ^= 1 << (i % 8);
        assert(!unseal(kb.receive, bad, o) && o.text.empty() && !o.fix.time);
    }
    for (size_t n = 0; n < p.size(); n++) assert(!unseal(kb.receive, Packet(p.begin(), p.begin() + n), o));
    assert(!unseal(kb.receive, Packet(256, kMessage), o));

    // Limits.
    Message m = sent;
    m.text    = std::string(kMaxText, 'x');
    assert(seal(ka.send, id, 1, m, p) && p.size() == kMaxPacket && unseal(kb.receive, p, o) && o.text == m.text);
    m.text += 'x';
    assert(!seal(ka.send, id, 1, m, p) && p.empty());
    m.text = "";
    assert(!seal(ka.send, id, 1, m, p));
    m.text = "a";
    assert(!seal(ka.send, id, 0, m, p));
    assert(seal(ka.send, id, (1ULL << 48) - 1, m, p) && unseal(kb.receive, p, o) && o.counter == (1ULL << 48) - 1);
    assert(!seal(ka.send, id, 1ULL << 48, m, p));

    // Scan packets.
    PacketType type;
    Key gotPub;
    assert(readHello(hello(kScan, alice.pub), type, gotPub) && type == kScan && gotPub == alice.pub);
    assert(!readHello(Packet(kHelloLen - 1, kScan), type, gotPub));
    assert(!readHello(Packet(kHelloLen, kMessage), type, gotPub));

    // GNSS text and age.
    assert(fixText({1798205782, 508521000, -11790000}) == "13:36:22Z 50.8521 -1.1790");
    assert(fixText({}) == "no GNSS fix");
    assert(fixAge({100}, {400}) == 300 && fixAge({}, {400}) == 0 && fixAge({100}, {}) == 0);

    // Contacts.
    const uint32_t node = 0xAABB0506;
    Contacts c;
    assert(c.add(node, bob.pub) == 0 && c.add(node, bob.pub) == 0 && c.label(0) == "Unit 0506");
    c.rename(0, "A name that is far too long");
    assert(c.label(0) == "A name that ");
    assert(c.add(node, eve.pub) == 0 && c.pub(0) == eve.pub && c.label(0) == "A name that ");  // same unit, new key
    for (uint8_t i = 1; i < kMaxContacts; i++) assert(c.add(i, Key{i}) == i);
    assert(c.add(99, Key{99}) == -1);
    c.remove(0);
    assert(c.count == kMaxContacts - 1 && c.find(eve.pub) < 0 && c.find(Key{1}) == 0);

    // Morse: every hex character has its own code.
    const char* const expected[] = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...",
                                    "---..", "----.", ".-",    "-...",  "-.-.",  "-..",   ".",     "..-."};
    for (int i = 0; i < 16; i++) assert(!strcmp(morseFor("0123456789ABCDEF"[i]), expected[i]));
    assert(!*morseFor('G'));

    // Replay guard.
    ReplayGuard g;
    assert(g.accept(id, 5) == ReplayGuard::Fresh);
    assert(g.accept(id, 5) == ReplayGuard::Replayed);
    assert(g.accept(id, 4) == ReplayGuard::Replayed);
    assert(g.accept(id, 9) == ReplayGuard::Fresh);
    for (uint8_t i = 1; i < 16; i++) assert(g.accept({i}, 1) == ReplayGuard::Fresh);
    for (uint8_t i = 16; i < 48; i++) assert(g.accept({i}, 1) == ReplayGuard::Fresh);
    assert(g.accept({99}, 1) == ReplayGuard::Full);
    assert(g.accept(id, 10) == ReplayGuard::Fresh);

    puts("All checks passed.");
}

// Checks identity, contacts and message numbers, with pretend flash (test/fake).
#undef NDEBUG
#include <Preferences.h>
#include <esp_random.h>

#include <cassert>
#include <cstdio>

#include "storage.h"

static Key random32() {
    Key k;
    esp_fill_random(k.data(), k.size());
    return k;
}

int main() {
    storage::begin(random32());
    const Identity first = storage::me;
    assert(first.pub != Key{});

    // Another unit, and the message it would send us.
    Identity sam;
    PairKeys samKeys;
    assert(makeIdentity(Key{42}, sam, storage::random) && pairKeys(sam, storage::me.pub, samKeys, storage::random));
    Packet packet;
    Opened msg;
    assert(seal(samKeys.send, idOf(sam.pub), 5, {{}, "hi"}, packet));

    assert(storage::openMessage(packet, msg) < 0);  // not a contact yet
    assert(storage::addContact(1, storage::me.pub) && storage::addContact(1, Key{}));
    assert(!storage::addContact(1, sam.pub));
    assert(!storage::renameContact(0, "Sam"));

    // Identity, message numbers, contacts and replay memory all survive a restart.
    assert(storage::nextCounter() == 2);
    storage::contacts = {};
    storage::begin(random32());
    assert(storage::me.secret == first.secret && storage::nextCounter() == 3);
    assert(storage::contacts.label(0) == "Sam");
    assert(storage::openMessage(packet, msg) == 0 && msg.text == "hi");
    assert(storage::acceptMessage(0, 5) == ReplayGuard::Fresh);
    storage::begin(random32());
    assert(storage::acceptMessage(0, 5) == ReplayGuard::Replayed);

    // Nothing is accepted or sent that can't be remembered.
    flashBroken = true;
    assert(storage::acceptMessage(0, 6) == ReplayGuard::Unsaved);
    assert(storage::nextCounter() == 0);
    assert(storage::renameContact(0, "x"));
    flashBroken = false;

    // Removing a contact stops their messages being read.
    assert(!storage::removeContact(0) && storage::openMessage(packet, msg) < 0);

    puts("All storage checks passed.");
}

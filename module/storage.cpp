#include "storage.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_random.h>

Identity storage::me;
Contacts storage::contacts;

static Preferences prefs;
static ReplayGuard guard;
static PairKeys keys[kMaxContacts];  // worked out from the contacts, never saved
static uint64_t counter = 0;

int storage::random(void*, unsigned char* out, size_t len) {
    esp_fill_random(out, len);
    return 0;
}

static void makeKeys() {
    for (int i = 0; i < storage::contacts.count; i++) {
        // A key that can't be used stays random, so nothing can be sent to or read from it.
        if (!pairKeys(storage::me, storage::contacts.pub(i), keys[i], storage::random)) {
            esp_fill_random(&keys[i], sizeof(keys[i]));
        }
    }
}

static const char* saveContacts() {
    makeKeys();
    return prefs.putBytes("people", &storage::contacts, sizeof(Contacts)) == sizeof(Contacts) ? nullptr
                                                                                              : "Could not save contacts";
}

void storage::begin(const Key& fresh) {
    prefs.begin("vundu_morse", false);
    prefs.getBytes("peers", &guard, sizeof(guard));
    if (prefs.getBytes("people", &contacts, sizeof(contacts)) != sizeof(contacts) || contacts.count > kMaxContacts) {
        contacts = {};
    }

    // Reusing a nonce would break AES-GCM. The key pair and message counter live and die together: if
    // either is missing, make a new identity, so old nonces can't come back. The counter is written last.
    counter = prefs.getULong64("counter", 0);
    if (counter == 0 || prefs.getBytes("identity", &me, sizeof(me)) != sizeof(me)) {
        counter = 0;
        prefs.remove("counter");
        if (makeIdentity(fresh, me, random) && prefs.putBytes("identity", &me, sizeof(me)) == sizeof(me) &&
            prefs.putULong64("counter", 1) == 8) {
            counter = 1;
        }
    }
    makeKeys();
}

uint64_t storage::nextCounter() {
    if (counter == 0 || prefs.putULong64("counter", counter + 1) != 8) return 0;
    return ++counter;
}

const Key& storage::sendKey(int contact) { return keys[contact].send; }

int storage::openMessage(const Packet& packet, Opened& out) {
    for (int i = 0; i < contacts.count; i++) {
        if (unseal(keys[i].receive, packet, out)) return i;
    }
    return -1;
}

ReplayGuard::Result storage::acceptMessage(int contact, uint64_t number) {
    // Counted against the contact's key, not what the packet claims, so one contact can't affect another.
    const auto result = guard.accept(idOf(contacts.pub(contact)), number);
    // If it can't be saved, the message could be played back after a restart, so don't accept it.
    if (result == ReplayGuard::Fresh && prefs.putBytes("peers", &guard, sizeof(guard)) != sizeof(guard)) {
        return ReplayGuard::Unsaved;
    }
    return result;
}

const char* storage::addContact(uint32_t node, const Key& pub) {
    PairKeys check;
    if (pub == me.pub || !pairKeys(me, pub, check, random)) return "That key can't be used";
    return contacts.add(node, pub) < 0 ? "Contacts are full: remove one" : saveContacts();
}

const char* storage::renameContact(int contact, const std::string& name) {
    contacts.rename(contact, name);
    return saveContacts();
}

const char* storage::removeContact(int contact) {
    contacts.remove(contact);
    return saveContacts();
}

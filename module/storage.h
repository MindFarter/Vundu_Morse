#pragma once
// What survives a restart (in flash): this unit's key pair, its contacts and the message numbers.
#include "contacts.h"

namespace storage {
extern Identity me;
extern Contacts contacts;  // change it only through the functions below

void begin(const Key& random);  // fresh true random bytes, used only if a new identity is needed

// The next never-used message number, already saved to flash. 0 if it could not be saved.
uint64_t nextCounter();

int random(void*, unsigned char* out, size_t len);  // Rng for message.h

const Key& sendKey(int contact);
int openMessage(const Packet& packet, Opened& out);  // the contact it came from, or -1
ReplayGuard::Result acceptMessage(int contact, uint64_t counter);

// These return nullptr when it worked, or the problem in words.
const char* addContact(uint32_t node, const Key& pub);
const char* renameContact(int contact, const std::string& name);
const char* removeContact(int contact);
}  // namespace storage

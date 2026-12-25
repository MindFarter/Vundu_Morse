#pragma once
// Draws the five screens. It only reads AppState, and never touches the radio or a secret key.
#include <OLEDDisplay.h>

#include <string>
#include <vector>

#include "contacts.h"

enum class View : uint8_t { Compose, Morse, Inbox, People, Nearby };
constexpr int kViews        = 5;
constexpr size_t kMaxNearby = 16;

struct InboxItem {
    std::string from;
    std::string text;
    int rssi;
    uint64_t seq;
    Fix fix;
    bool old;   // sent well before or after it arrived, by GNSS time
    bool mine;  // we sent it, and `from` is who it went to
};

struct Found {  // a unit heard while scanning
    uint32_t node;
    Key pub;
    int rssi;
};

struct AppState {
    View view = View::Compose;
    bool open = false;  // the keys are ours; otherwise Meshtastic has them
    std::string draft;
    std::string hex;               // last message sent or received: ciphertext + tag
    std::vector<InboxItem> inbox;  // the chat, newest first
    std::string status;
    int scroll = 0;
    const Contacts* contacts = nullptr;
    int target  = -1;  // contact Compose sends to, -1 = none chosen
    int cursor  = 0;   // row on Contacts or Nearby
    bool naming = false;
    std::string name;
    std::vector<Found> nearby;
    std::string code;  // not empty while asking "is this code the same?"
    std::string me;    // this unit's name
    bool gnssFix = false;
};

void drawUi(OLEDDisplay* d, const AppState& s, int16_t x, int16_t y);
int maxScroll(const AppState& s);

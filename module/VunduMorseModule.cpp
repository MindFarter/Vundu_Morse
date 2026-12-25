#include "VunduMorseModule.h"

#include <algorithm>

#include "Channels.h"
#include "GPSStatus.h"
#include "HardwareRNG.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PowerFSM.h"
#include "Router.h"
#include "gps/RTC.h"
#include "graphics/Screen.h"
#include "main.h"
#include "modules/NodeInfoModule.h"

#include "storage.h"

static constexpr size_t kInboxMax = 20;
static constexpr int32_t kMaxAge = 120; // seconds of GNSS time difference before a message is flagged

static Fix currentFix()
{
    Fix fix;
    if (!gpsStatus || !gpsStatus->getHasLock())
        return fix;
    fix.time = getValidTime(RTCQualityGPS);
    fix.latE7 = gpsStatus->getLatitude();
    fix.lonE7 = gpsStatus->getLongitude();
    return fix;
}

// Meshtastic would otherwise share position under the channel key, which by default is public.
static void stopPositionSharing()
{
    bool changed = false;
    for (int i = 0; i < channels.getNumChannels(); i++) {
        meshtastic_Channel c = channels.getByIndex(i);
        if (c.role == meshtastic_Channel_Role_DISABLED ||
            (c.settings.has_module_settings && c.settings.module_settings.position_precision == 0))
            continue;
        c.settings.has_module_settings = true;
        c.settings.module_settings.position_precision = 0;
        channels.setChannel(c);
        changed = true;
    }
    if (changed)
        nodeDB->saveToDisk(SEGMENT_CHANNELS);
}

VunduMorseModule::VunduMorseModule()
    : SinglePortModule("vundumorse", meshtastic_PortNum_PRIVATE_APP), concurrency::OSThread("VunduMorse")
{
    app.contacts = &storage::contacts;
    if (inputBroker)
        inputObserver.observe(inputBroker);
}

// Runs on the first turn of the thread, once the radio is up and can add to the random numbers.
void VunduMorseModule::start()
{
    Key fresh;
    if (!HardwareRNG::fill(fresh.data(), fresh.size(), true))
        return;
    storage::begin(fresh);
    stopPositionSharing();
    app.me = unitName(nodeDB->getNodeNum());
    app.status = storage::contacts.count ? "Ready. Choose who in Contacts" : "Press S in Nearby to find others";
    if (!storage::contacts.count)
        app.view = View::Nearby;
    started = true;
}

int32_t VunduMorseModule::runOnce()
{
    if (!started) {
        start();
        return 500;
    }
    if (replyAt && static_cast<int32_t>(millis() - replyAt) >= 0) {
        replyAt = 0;
        sendPacket(hello(kHere, storage::me.pub), NODENUM_BROADCAST);
    }
    if (app.gnssFix != (currentFix().time != 0)) {
        app.gnssFix = !app.gnssFix;
        redraw();
    }
    return 500;
}

// Messages are only ever sent with Meshtastic's public key encryption around them.
bool VunduMorseModule::sendPacket(const Packet &packet, uint32_t to)
{
    meshtastic_MeshPacket *p = allocDataPacket();
    if (!p)
        return false;
    p->to = to;
    if (to != NODENUM_BROADCAST) {
        p->pki_encrypted = true;
        p->want_ack = true;
    }
    memcpy(p->decoded.payload.bytes, packet.data(), packet.size());
    p->decoded.payload.size = packet.size();
    return service->sendToMesh(p, RX_SRC_LOCAL, false) == ERRNO_OK;
}

void VunduMorseModule::redraw(bool jumpHere)
{
    UIFrameEvent e;
    e.action = UIFrameEvent::Action::REDRAW_ONLY;
    if (jumpHere && screen && !screen->isShowingModuleFrame(this)) {
        wantFocus = true;
        e.action = UIFrameEvent::Action::REGENERATE_FRAMESET;
    }
    notifyObservers(&e);
}

// Only while our screen is up, so Meshtastic's own screens keep their keys.
bool VunduMorseModule::interceptingKeyboardInput()
{
    return app.open && screen && screen->isShowingModuleFrame(this);
}

bool VunduMorseModule::isRequestingFocus()
{
    const bool wanted = wantFocus;
    wantFocus = false;
    return wanted;
}

void VunduMorseModule::drawFrame(OLEDDisplay *display, OLEDDisplayUiState *, int16_t x, int16_t y)
{
    drawUi(display, app, x, y);
}

void VunduMorseModule::show(View view)
{
    app.view = view;
    app.scroll = 0;
    app.naming = false;
    app.cursor = 0;
    app.code.clear();
    confirmRemove = false;
}

void VunduMorseModule::remember(const InboxItem &item)
{
    app.inbox.insert(app.inbox.begin(), item);
    if (app.inbox.size() > kInboxMax)
        app.inbox.pop_back();
}

void VunduMorseModule::sendDraft()
{
    if (app.draft.empty())
        return;
    if (app.target < 0) {
        app.status = "Choose who to send to in Contacts";
        return;
    }
    const uint32_t node = storage::contacts.node(app.target);
    meshtastic_NodeInfoLite_public_key_t radioKey = {0, {0}};
    if (!nodeDB->copyPublicKey(node, radioKey)) {
        if (nodeInfoModule)
            nodeInfoModule->sendOurNodeInfo(node, true);
        app.status = "No radio key from them yet, try again";
        return;
    }
    // Every attempt uses a new number, even after a failed send, so a nonce is never used twice.
    const uint64_t number = storage::nextCounter();
    const Fix fix = currentFix();
    Packet packet;
    if (!number || !seal(storage::sendKey(app.target), idOf(storage::me.pub), number, {fix, app.draft}, packet)) {
        app.status = "Not sent: flash storage problem";
        return;
    }
    if (!sendPacket(packet, node)) {
        app.status = "Not sent: radio refused it";
        return;
    }
    app.hex = screenHex(packet);
    remember({storage::contacts.label(app.target), app.draft, 0, number, fix, false, true});
    app.status = "Sent #" + std::to_string(number) + ": " + app.draft;
    app.draft.clear();
    show(View::Morse);
}

ProcessMessage VunduMorseModule::handleReceived(const meshtastic_MeshPacket &mp)
{
    if (!started || isFromUs(&mp))
        return ProcessMessage::CONTINUE;
    const Packet packet(mp.decoded.payload.bytes, mp.decoded.payload.bytes + mp.decoded.payload.size);

    PacketType type;
    Found found{getFrom(&mp), {}, mp.rx_rssi};
    if (readHello(packet, type, found.pub)) {
        if (found.pub == storage::me.pub || !app.code.empty()) // don't change the list under someone comparing codes
            return ProcessMessage::STOP;
        auto at = std::find_if(app.nearby.begin(), app.nearby.end(), [&](const Found &f) { return f.node == found.node; });
        if (at != app.nearby.end())
            *at = found;
        else if (app.nearby.size() < kMaxNearby)
            app.nearby.push_back(found);
        // A random wait, so that several units don't answer on top of each other.
        if (type == kScan && !replyAt)
            replyAt = millis() + 200 + random(8000);
        redraw();
        return ProcessMessage::STOP;
    }

    if (!mp.pki_encrypted || !isToUs(&mp))
        return ProcessMessage::CONTINUE;
    Opened msg;
    const int from = storage::openMessage(packet, msg);
    if (from < 0)
        return ProcessMessage::CONTINUE; // not from a contact
    switch (storage::acceptMessage(from, msg.counter)) {
    case ReplayGuard::Replayed:
        app.status = "Rejected: old message repeated";
        break;
    case ReplayGuard::Full:
        app.status = "Rejected: replay memory full";
        break;
    case ReplayGuard::Unsaved:
        app.status = "Rejected: flash storage problem";
        break;
    case ReplayGuard::Fresh: {
        const std::string name = storage::contacts.label(from);
        const int32_t age = fixAge(msg.fix, currentFix());
        const bool old = age > kMaxAge || age < -kMaxAge;
        remember({name, msg.text, mp.rx_rssi, msg.counter, msg.fix, old, false});
        app.status = name + (old ? ", TIME OFF: " : ": ") + msg.text;
        const bool jump = app.draft.empty() && !app.naming && app.code.empty(); // never take the screen away mid-task
        if (jump) {
            app.hex = screenHex(packet);
            show(View::Morse);
        }
        powerFSM.trigger(EVENT_RECEIVED_MSG); // wake the screen
        redraw(jump);
        return ProcessMessage::STOP;
    }
    }
    redraw();
    return ProcessMessage::STOP;
}

void VunduMorseModule::contactKey(const InputEvent *event, char c)
{
    const int i = app.cursor;
    if (i >= storage::contacts.count)
        return;
    if (app.naming) {
        if (event->inputEvent == INPUT_BROKER_SELECT) {
            app.naming = false;
            const char *problem = storage::renameContact(i, app.name);
            app.status = problem ? problem : "Name saved";
        } else if (event->inputEvent == INPUT_BROKER_BACK) {
            if (!app.name.empty())
                app.name.pop_back();
        } else if (c && app.name.size() < kNameLen) {
            app.name += c;
        }
        return;
    }
    if (event->inputEvent == INPUT_BROKER_SELECT) {
        app.target = i;
        show(View::Compose);
        app.status = "Sending to " + storage::contacts.label(i);
    } else if (toupper(c) == 'N') {
        app.naming = true;
        app.name = storage::contacts.list[i].name;
    } else if (toupper(c) == 'D') {
        if (!confirmRemove) {
            confirmRemove = true;
            app.status = "Remove " + storage::contacts.label(i) + "? D again";
            return;
        }
        confirmRemove = false;
        if (app.target == i)
            app.target = -1;
        else if (app.target > i)
            app.target--;
        const char *problem = storage::removeContact(i);
        app.cursor = std::max(0, i - 1);
        app.status = problem ? problem : "Contact removed";
    }
}

void VunduMorseModule::nearbyKey(const InputEvent *event, char c)
{
    if (!app.code.empty()) { // only Y or N answer the question
        if (toupper(c) == 'Y') {
            const Found &f = app.nearby[app.cursor];
            const char *problem = storage::addContact(f.node, f.pub);
            app.status = problem ? problem : "Saved. Name it in Contacts";
            if (!problem && nodeInfoModule)
                nodeInfoModule->sendOurNodeInfo(f.node, true); // swap Meshtastic's own keys too
        } else if (toupper(c) == 'N') {
            app.status = "Not saved";
        } else {
            return;
        }
        app.code.clear();
    } else if (toupper(c) == 'S') {
        app.nearby.clear();
        app.cursor = 0;
        app.status = sendPacket(hello(kScan, storage::me.pub), NODENUM_BROADCAST) ? "Scanning, wait 10 seconds"
                                                                                  : "Could not scan";
    } else if (event->inputEvent == INPUT_BROKER_SELECT && app.cursor < static_cast<int>(app.nearby.size())) {
        app.code = safetyCode(storage::me.pub, app.nearby[app.cursor].pub);
        app.status = "Both of you must add each other";
    }
}

// Returning 1 stops the key going any further.
int VunduMorseModule::handleInput(const InputEvent *event)
{
    if (!started || !screen)
        return 0;
    const char c = event->inputEvent == INPUT_BROKER_ANYKEY && event->kbchar >= ' ' && event->kbchar <= '~'
                       ? static_cast<char>(event->kbchar)
                       : 0;

    if (!screen->isShowingModuleFrame(this)) {
        if (app.open) {
            app.open = false;
            inputBroker->menuMode = true;
        }
        return 0;
    }
    if (!app.open) {
        if (event->inputEvent != INPUT_BROKER_SELECT)
            return c && c != ' '; // don't let typing here open Meshtastic's public composer
        app.open = true;
    } else if (event->inputEvent == INPUT_BROKER_CANCEL) {
        if (app.naming || !app.code.empty()) {
            app.naming = false;
            app.code.clear();
        } else {
            app.open = false;
        }
    } else if (event->kbchar == INPUT_BROKER_MSG_TAB) {
        show(static_cast<View>((static_cast<int>(app.view) + 1) % kViews));
    } else if (event->inputEvent == INPUT_BROKER_UP || event->inputEvent == INPUT_BROKER_DOWN) {
        const int step = event->inputEvent == INPUT_BROKER_UP ? -1 : 1;
        if (app.view != View::People && app.view != View::Nearby) {
            app.scroll = std::max(0, std::min(maxScroll(app), app.scroll + step));
        } else if (!app.naming && app.code.empty()) {
            const int rows = app.view == View::People ? storage::contacts.count : app.nearby.size();
            app.cursor = std::max(0, std::min(rows - 1, app.cursor + step));
            confirmRemove = false; // the second D must be for the same contact
        }
    } else if (app.view == View::People) {
        contactKey(event, c);
    } else if (app.view == View::Nearby) {
        nearbyKey(event, c);
    } else {
        if (app.view == View::Morse && c)
            show(View::Compose); // typing goes straight to Compose, so a message arriving can't swallow letters
        if (app.view == View::Compose) {
            if (event->inputEvent == INPUT_BROKER_SELECT)
                sendDraft();
            else if (event->inputEvent == INPUT_BROKER_BACK && !app.draft.empty())
                app.draft.pop_back();
            else if (c && app.draft.size() < kMaxText)
                app.draft += c;
        }
    }
    // Typing needs punctuation; lists need it to act as arrows without holding Fn.
    inputBroker->menuMode = !(app.open && (app.view == View::Compose || app.naming));
    redraw();
    return 1;
}

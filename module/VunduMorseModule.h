#pragma once
// Vundu Morse inside Meshtastic. Meshtastic moves the packets; this adds its own end-to-end
// encryption between saved contacts, and the Morse screen.
#include "concurrency/OSThread.h"
#include "input/InputBroker.h"
#include "mesh/SinglePortModule.h"

#include "ui.h"

class VunduMorseModule : public SinglePortModule, private concurrency::OSThread, public Observable<const UIFrameEvent *>
{
  public:
    VunduMorseModule();

  protected:
    int32_t runOnce() override;
    ProcessMessage handleReceived(const meshtastic_MeshPacket &mp) override;

    bool wantUIFrame() override { return true; }
    Observable<const UIFrameEvent *> *getUIFrameObservable() override { return this; }
    bool interceptingKeyboardInput() override;
    bool isRequestingFocus() override;
    void drawFrame(OLEDDisplay *display, OLEDDisplayUiState *state, int16_t x, int16_t y) override;

  private:
    AppState app;
    bool started       = false;
    bool wantFocus     = false;
    bool confirmRemove = false; // D waiting for a second press
    uint32_t replyAt   = 0;     // when to answer a scan, 0 = nothing to answer

    CallbackObserver<VunduMorseModule, const InputEvent *> inputObserver =
        CallbackObserver<VunduMorseModule, const InputEvent *>(this, &VunduMorseModule::handleInput);

    void start();
    int handleInput(const InputEvent *event);
    void contactKey(const InputEvent *event, char c);
    void nearbyKey(const InputEvent *event, char c);
    void remember(const InboxItem &item);
    void sendDraft();
    bool sendPacket(const Packet &packet, uint32_t to);
    void show(View view);
    void redraw(bool jumpHere = false);
};

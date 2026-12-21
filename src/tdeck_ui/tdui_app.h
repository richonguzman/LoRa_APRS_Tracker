/* T-Deck Plus UI - public API used by the firmware bridge and the simulator.
 * GPL-3.0-or-later.
 */
#ifndef TDUI_APP_H_
#define TDUI_APP_H_

#include "tdui_gfx.h"
#include "tdui_model.h"

enum TdBall : uint8_t { TDB_UP = 0, TDB_DOWN, TDB_LEFT, TDB_RIGHT };
enum TdTouch : uint8_t { TDT_DOWN = 0, TDT_MOVE, TDT_UP };

// Keys: printable ASCII, 8 = backspace, 13 = enter, 27 = escape.
#define TDK_BACKSPACE   8
#define TDK_ENTER       13
#define TDK_ESC         27

namespace TDUI {
    void        begin(TdModel* model, const TdHost* host);
    TdModel&    model();

    // Fills m->shortcuts with the built-in quick messages (upstream's APRSThursday / WX / email / services).
    // The bridge calls it only when no saved list exists; users can then edit or delete every one.
    void        loadDefaultShortcuts(TdModel* m);

    // Boot screen: shown from begin() until bootDone(). The bridge reports progress while upstream sets up.
    void        bootStatus(const char* text, uint8_t percent);
    void        bootDone();

    // Input. Any input also wakes the screen; the input that wakes it is swallowed.
    void        key(uint8_t ch);
    void        trackball(uint8_t dir);                 // a roll step
    void        trackballButton(bool down);             // centre button: click, hold = long press / unlock
    void        touch(uint8_t state, int x, int y);

    // Events from the radio side. They update the model, raise notifications and alerts.
    void        onMessage(const char* from, const char* text);
    void        onOutgoingState(const char* to, uint8_t state);
    // symTable / symCode: the packet's APRS symbol (upstream lastReceivedPacket.symbol / overlay), 0 when unknown.
    void        onStationHeard(const char* call, int32_t distM, int16_t bearing, int16_t rssi, int8_t snr, const char* comment,
                               char symTable = 0, char symCode = 0);
    void        onBeaconSent();
    // The radio starts / stops transmitting (any packet): lights the TX indicator behind the callsign.
    void        onTransmit(bool on);
    // A message to `to` with this text and message number has just gone out on air (first time: "sent hh:mm").
    void        onMessageTransmitted(const char* to, const char* text, const char* msgId);
    // `from` confirmed (ok) or rejected our message number msgId (empty: the newest one to them).
    void        onAck(const char* from, const char* msgId, bool ok);
    void        onLowBattery();
    void        onGpsFix(bool fix);
    void        onBluetooth(bool connected);

    // Call often (every loop). Returns true when the screen needs a redraw.
    bool        tick();
    void        render(TdGfx& g);
    void        markDirty();
    bool        screenOn();
    bool        locked();
}

#endif

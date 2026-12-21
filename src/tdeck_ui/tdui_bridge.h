/* T-Deck Plus UI - firmware bridge between upstream (Config, radio, GPS, messages) and the UI core.
 * Built only in the ttgo_t_deck_plus_ui environment (-D TDECK_UI). It uses the T-Deck Plus pins from
 * variants/ttgo_t_deck_plus/board_pinout.h and the drivers upstream already set up (TFT sprite,
 * GT911 touch, keyboard at I2C 0x55, trackball pins). The only hardware it adds is the speaker,
 * on the board's own I2S pins (DAC_I2S_BCK / DAC_I2S_WS / DAC_I2S_DOUT on SPK_I2S_PORT).
 * GPL-3.0-or-later.
 */
#ifndef TDUI_BRIDGE_H_
#define TDUI_BRIDGE_H_

#if defined(TTGO_T_DECK_PLUS) && defined(TDECK_UI)

#include <Arduino.h>
#include "lora_utils.h"

namespace TDUI_Bridge {
    bool    active();                                   // true once the UI owns the screen
    void    begin();                                    // right after displaySetup(): boot screen
    void    setupDone();                                // end of setup(): load Config into the UI
    void    loop();                                     // in loop(), instead of upstream's keyboard / trackball / touch handling
    void    onPacket(const ReceivedLoRaPacket& packet); // in loop(), after MSG_Utils::checkReceivedMessage()
    void    upstreamText(const String& header, const String& line1, const String& line2);   // upstream displayShow(), routed here

    // Pin safety. On the T-Deck Plus every free-pin option in tracker_conf.json lands on something
    // the board already uses (PTT 4 = battery sense, Tx LED 13 = radio BUSY, message LED 2 = trackball,
    // buzzer 33/25 = PSRAM / not on the S3), so this build keeps them all off, whatever the file or the
    // web page says. Returns true when it had to change something.
    // Around the radio transmit in LoRa_Utils::sendNewPacket(): TX indicator, and "sent" for our messages.
    void        onTx(bool on, const String& packet);

    bool        lockPins();
    const char* webLockScript();                        // served as /script.js by the web setup page
}

#endif
#endif

/* Copyright (C) 2026 Ricardo Guzman - CE2RXU
 *
 * This file is part of LoRa APRS Tracker.
 *
 * LoRa APRS Tracker is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * LoRa APRS Tracker is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with LoRa APRS Tracker. If not, see <https://www.gnu.org/licenses/>.
 */

#include <NimBLEDevice.h>
#include "configuration.h"
#include "lora_utils.h"
#include "kiss_utils.h"
#include "ble_utils.h"
#include "display.h"
#include "utils.h"
#include "logger.h"

#define BLE_CHUNK_SIZE  512
#define MAX_KISS_BUFFER 1024


// APPLE - APRS.fi app
#define SERVICE_UUID_0            "00000001-ba2a-46c9-ae49-01b0961f68bb"
#define CHARACTERISTIC_UUID_TX_0  "00000003-ba2a-46c9-ae49-01b0961f68bb"
#define CHARACTERISTIC_UUID_RX_0  "00000002-ba2a-46c9-ae49-01b0961f68bb"

// ANDROID - BLE Terminal app (Serial Bluetooth Terminal from Playstore)
#define SERVICE_UUID_1            "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX_1  "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX_1  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

BLEServer               *pServer;
BLECharacteristic       *pCharacteristicTx;
BLECharacteristic       *pCharacteristicRx;

extern Configuration    Config;
extern logging::Logger  logger;
extern bool             bluetoothConnected;
extern bool             bluetoothActive;
#ifdef HAS_BOARD_SLEEP
    extern Beacon       *currentBeacon;
#endif

bool    shouldSendBLEtoLoRa     = false;
String  BLEToLoRaPacket         = "";
String  kissSerialBuffer        = "";
volatile bool bleIsStopping     = false;
bool    bleMenuToggled          = false;    // changed in the menu: until the next restart, as it is not saved


class MyServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer) {
        bluetoothConnected = true;
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "BLE", "%s", "BLE Client Connected");
        #ifdef RPC_MicroTracker
            digitalWrite(13, LOW);    // Led BT/BLE
        #endif
        delay(100);
    }

    void onDisconnect(NimBLEServer* pServer) {
        bluetoothConnected = false;
        if (bleIsStopping) return;      // the phone was connected when BLE was turned off: do not advertise again
        logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "BLE", "%s", "BLE client Disconnected, Started Advertising");
        #ifdef RPC_MicroTracker
            digitalWrite(13, HIGH);    // Led BT/BLE
        #endif
        delay(100);
        pServer->startAdvertising();
    }
};

class MyCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *pCharacteristic) {
        if (Config.bluetooth.useKISS) {   // KISS (AX.25)
            std::string receivedData = pCharacteristic->getValue();

            for (uint8_t c : receivedData) {                                                // save all received data from buffer
                kissSerialBuffer += (char)c;
            }
            if (kissSerialBuffer.length() > MAX_KISS_BUFFER) {                              // buffer overflow protection
                kissSerialBuffer = "";
                return;
            }

            int maxIterations = 10;                                                        // infinite loop protection
            while (maxIterations-- > 0) {

                if (kissSerialBuffer.length() == 0) break;                                  // empty buffer protection

                int fendIndex = -1;
                if (kissSerialBuffer.charAt(0) == (char)KissChar::FEND) {                   // starts with FEND???
                    for (int i = 1; i < kissSerialBuffer.length(); i++) {                   // look for next FEND
                        if (kissSerialBuffer.charAt(i) == (char)KissChar::FEND) {
                            fendIndex = i;
                            break;
                        }
                    }
                } else {
                    int firstFendIndex = kissSerialBuffer.indexOf((char)KissChar::FEND);    // find first FEND byte to discard leading corrupted bytes
                    if (firstFendIndex != -1) {
                        kissSerialBuffer.remove(0, firstFendIndex);                         // delete corrupted data before FEND
                    } else {
                        kissSerialBuffer = "";                                              // if no FEND found, delete all
                        break;
                    }
                    continue;
                }

                if (fendIndex == -1) {                                                      // exit: no FEND byte to process the kissSerialBuffer (yet)
                    break;
                }

                String frame = kissSerialBuffer.substring(0, fendIndex + 1);                // extract full frame (With FEND at start and end)
                kissSerialBuffer.remove(0, fendIndex + 1);

                if (frame.length() >= 4) {                                                  // FEND | CMD | DATA | FEND
                    bool isDataFrame    = false;
                    BLEToLoRaPacket     = KISS_Utils::decodeKISS(frame, isDataFrame);
                    if (isDataFrame) shouldSendBLEtoLoRa = true;
                }
            }
        } else {                            // TNC2
            std::string receivedData = pCharacteristic->getValue();
            String receivedString = "";
            for (int i = 0; i < receivedData.length(); i++) receivedString += receivedData[i];
            BLEToLoRaPacket = receivedString;
            shouldSendBLEtoLoRa = true;
        }
    }
};

namespace BLE_Utils {

    void stop() {
        if (!BLEDevice::getInitialized()) return;
        bleIsStopping       = true;
        bluetoothConnected  = false;
        BLEDevice::deinit(true);        // true: deletes the server too, or the next setup() would add the services again
        bleIsStopping       = false;
        if (BLEDevice::getInitialized()) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "BLE", "Could not be turned off");
            return;
        }
        pServer             = nullptr;
        pCharacteristicTx   = nullptr;
        pCharacteristicRx   = nullptr;
        bluetoothConnected  = false;
        shouldSendBLEtoLoRa = false;
        BLEToLoRaPacket     = "";
        kissSerialBuffer    = "";
    }

    void setup() {
        String BLEid = Config.bluetooth.deviceName;
        BLEDevice::init(BLEid.c_str());
        pServer = BLEDevice::createServer();
        pServer->setCallbacks(new MyServerCallbacks());

        BLEService *pService = nullptr;

        //  KISS (AX.25) or TNC2
        bool useKISS = Config.bluetooth.useKISS;
        pService = pServer->createService(useKISS ? SERVICE_UUID_0 : SERVICE_UUID_1);
        pCharacteristicTx = pService->createCharacteristic(useKISS ? CHARACTERISTIC_UUID_TX_0 : CHARACTERISTIC_UUID_TX_1, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
        pCharacteristicRx = pService->createCharacteristic(useKISS ? CHARACTERISTIC_UUID_RX_0 : CHARACTERISTIC_UUID_RX_1, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);

        if (pService != nullptr) {
            static MyCallbacks rxCallbacks;         // the library never deletes it: only one for every setup()
            pCharacteristicRx->setCallbacks(&rxCallbacks);
            pService->start();

            BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
            pAdvertising->addServiceUUID(useKISS ? SERVICE_UUID_0 : SERVICE_UUID_1);

            pServer->getAdvertising()->setScanResponse(true);
            pServer->getAdvertising()->setMinPreferred(0x06);
            pServer->getAdvertising()->setMaxPreferred(0x0C);
            pAdvertising->start();
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "BLE", "%s", "Waiting for BLE central to connect...");
        } else {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_ERROR, "BLE", "Failed to create BLE service");
        }
    }

    #ifdef HAS_BOARD_SLEEP
        void checkEcoMode() {
            const bool shouldBeActive = Config.bluetooth.active != bleMenuToggled && currentBeacon->ecoMode != 2;
            if (shouldBeActive == bluetoothActive) return;

            static uint16_t changes     = 0;
            const uint32_t freeBefore   = ESP.getFreeHeap();
            const uint32_t start        = millis();
            if (shouldBeActive) {
                setup();
            } else {
                stop();
                if (BLEDevice::getInitialized()) ESP.restart();     // it starts again with BLE off
            }
            bluetoothActive = shouldBeActive;
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_INFO, "BLE", "%s (change %u, %u ms), free heap %u -> %u, largest block %u", bluetoothActive ? "ON" : "OFF",
                        ++changes, (unsigned int)(millis() - start), (unsigned int)freeBefore, (unsigned int)ESP.getFreeHeap(), (unsigned int)ESP.getMaxAllocHeap());
        }
    #endif

    void sendToLoRa() {
        if (!shouldSendBLEtoLoRa) return;

        logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "BLE Tx", "%s", BLEToLoRaPacket.c_str());
        Utils::wakeDisplay();
        displayShow("BLE Tx >>", "", BLEToLoRaPacket, 1000);
        LoRa_Utils::sendNewPacket(BLEToLoRaPacket);
        BLEToLoRaPacket = "";
        shouldSendBLEtoLoRa = false;
    }

    void txBLE(uint8_t p) {
        pCharacteristicTx->setValue(&p,1);
        pCharacteristicTx->notify();
        delay(3);
    }

    void txToPhoneOverBLE(const String& frame) {
        if (Config.bluetooth.useKISS) {   // KISS (AX.25)
            const String kissEncodedFrame = KISS_Utils::encodeKISS(frame);

            const char* t   = kissEncodedFrame.c_str();
            int length      = kissEncodedFrame.length();
            for (int i = 0; i < length; i += BLE_CHUNK_SIZE) {
                int chunkSize = (length - i < BLE_CHUNK_SIZE) ? (length - i) : BLE_CHUNK_SIZE;

                uint8_t* chunk = new uint8_t[chunkSize];
                memcpy(chunk, t + i, chunkSize);

                pCharacteristicTx->setValue(chunk, chunkSize);
                pCharacteristicTx->notify();
                delete[] chunk;
                delay(200);
            }
        } else {        // TNC2
            for (int n = 0; n < frame.length(); n++) txBLE(frame[n]);
            txBLE('\n');
        }
    }

    void sendToPhone(const String& packet) {
        if (!packet.isEmpty() && bluetoothConnected) {
            logger.log(logging::LoggerLevel::LOGGER_LEVEL_DEBUG, "BLE Rx", "%s", packet.c_str());
            Utils::wakeDisplay();
            String receivedPacketString = "";
            for (int i = 0; i < packet.length(); i++) receivedPacketString += packet[i];
            txToPhoneOverBLE(receivedPacketString);
        }
    }

    uint16_t getNotifyChunkSize() {
        uint16_t mtu = 0;
        for (uint16_t connId : pServer->getPeerDevices()) {                                 // smallest MTU of connected peers
            uint16_t peerMTU = pServer->getPeerMTU(connId);
            if (peerMTU > 3 && (mtu == 0 || peerMTU < mtu)) mtu = peerMTU;
        }
        if (mtu == 0) mtu = 23;                                                             // BLE default MTU
        return mtu - 3;                                                                     // notify payload = MTU - 3
    }

    void sendNMEAToPhone(const String& sentence) {
        if (sentence.isEmpty() || !bluetoothConnected) return;
        const String line   = sentence + "\r\n";
        const uint8_t* data = (const uint8_t*)line.c_str();
        int length          = line.length();
        int chunkSize       = getNotifyChunkSize();
        for (int i = 0; i < length; i += chunkSize) {
            int size = (length - i < chunkSize) ? (length - i) : chunkSize;
            pCharacteristicTx->setValue(data + i, size);
            pCharacteristicTx->notify();
            delay(3);
        }
    }

}
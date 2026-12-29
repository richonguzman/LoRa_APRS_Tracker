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

#ifndef GPS_UTILS_H_
#define GPS_UTILS_H_

#include <Arduino.h>

// boards sold with one GPS or the other, or with a u-blox M10 that can sleep with a command
#if defined(TTGO_T_Beam_S3_SUPREME_V3) || defined(T5S3_EPAPER) || defined(TTGO_T_DECK_PRO) || defined(TTGO_T_DECK_PLUS)
    #define GPS_MODEL_CHANGES
    enum GPSModel {GPS_UNKNOWN, GPS_L76K, GPS_UBLOX_M10};
    extern GPSModel gpsModel;
#endif


namespace GPS_Utils {

    void    setup();
    void    calculateDistanceCourse(const String& callsign, double checkpointLatitude, double checkPointLongitude);
    void    getData();
    void    setDateFromData();
    void    calculateDistanceTraveled();
    void    calculateHeadingDelta(int speed);
    void    checkStartUpFrames();
    #ifdef THINKNODE_M5
        void resetIfSilent();       // after GPS Eco Mode or its switch it can wake up stuck
    #endif
    String  getCardinalDirection(float course);

}

#endif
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

#ifndef EPAPER_BOARD_H_
#define EPAPER_BOARD_H_

#include "board_pinout.h"

// Hardware of the boards with e-paper: same functions used by the rest of the firmware
#if defined(T5S3_EPAPER)
    #include "t5s3_board.h"
    namespace EPAPER_Board = T5S3_Board;
#elif defined(TTGO_T_DECK_PRO)
    #include "tdeckpro_board.h"
    namespace EPAPER_Board = TDeckPro_Board;
#endif

#endif

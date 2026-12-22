/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 ultramcu
 *
 * Part of guition-jc4880p4-bsp — board support for the Guition JC4880P443C_I_W
 * (ESP32-P4) 4.3" ST7701S 480x800 MIPI-DSI touch board.
 * https://github.com/ultramcu/guition-jc4880p4-bsp
 *
 * Pin values, DSI timings and the ST7701 init sequence were cross-referenced
 * against elik745i/ESP32-2432S024C-Remote (no license; hardware facts only)
 * and our own on-hardware bring-up. Full HW notes + schematic links:
 * https://github.com/ultramcu/guition-jc4880p443c-i-w
 */
// Pins of the Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3, read from the maker's schematic (Rev 1.2).
#pragma once
#define BOARD_P4_LCD_RST      27
#define BOARD_P4_LCD_BL       26      // on when low
#define BOARD_P4_DSI_LDO_CHAN 3
#define BOARD_P4_DSI_LDO_MV   2500
#define BOARD_P4_TOUCH_SDA    7
#define BOARD_P4_TOUCH_SCL    8
#define BOARD_P4_TOUCH_RST    -1      // not driven: the touch chip starts by itself
#define BOARD_P4_TOUCH_INT    -1      // polled

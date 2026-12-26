/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

// What the bytes mean. No AmigaOS code in here: tests/decode.c runs it on any computer.

#include <stdint.h>

#define NO_KEY 0xFF
#define KEY_UP 0x80

struct KeyDecoder {
    uint8_t extended; // after E0
    uint8_t skip;     // bytes left of the Pause key's
};

// The raw key code that `byte` completes, with KEY_UP for a release, or NO_KEY.
uint8_t decodeKey(struct KeyDecoder* decoder, uint8_t byte);

struct MouseDecoder {
    uint8_t size; // of a packet: 3, or 4 with a wheel
    uint8_t five; // the fourth byte has buttons as well
    uint8_t count;
    uint8_t packet[4];
};

#define MOUSE_LEFT 1
#define MOUSE_RIGHT 2
#define MOUSE_MIDDLE 4
#define MOUSE_FOURTH 8

struct MouseMove {
    int16_t x, y;  // right and down
    int16_t wheel; // notches down
    uint8_t buttons;
};

// Whether `byte` completes a packet, and what is in it.
int decodeMouse(struct MouseDecoder* decoder, uint8_t byte, struct MouseMove* move);

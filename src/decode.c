/* SPDX-License-Identifier: MPL-2.0 */
#include "decode.h"

// Set 1 of the PC keyboard's codes, which the controller makes of what the keyboard sends.
// Raw key codes are those of <libraries/keymap.h> in the NDK for AmigaOS 3.2, by the key's place.
// The PC has no Help key: that is F11, which the Amiga never had.
#define __ NO_KEY
static const uint8_t plain[0x59] = {
    /*      0/8   1/9   2/A   3/B   4/C   5/D   6/E   7/F */
    /*00*/ __,   0x45, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
    /*08*/ 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x41, 0x42,
    /*10*/ 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    /*18*/ 0x18, 0x19, 0x1A, 0x1B, 0x44, 0x63, 0x20, 0x21,
    /*20*/ 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29,
    /*28*/ 0x2A, 0x00, 0x60, 0x0D, 0x31, 0x32, 0x33, 0x34,
    /*30*/ 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x61, 0x5D,
    /*38*/ 0x64, 0x40, 0x62, 0x50, 0x51, 0x52, 0x53, 0x54,
    /*40*/ 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x3D, // Num Lock and Scroll Lock: the Amiga's ( and )
    /*48*/ 0x3E, 0x3F, 0x4A, 0x2D, 0x2E, 0x2F, 0x5E, 0x1D,
    /*50*/ 0x1E, 0x1F, 0x0F, 0x3C, 0x6D, __,   0x30, 0x5F, // Alt and Print Screen; the key beside left Shift
    /*58*/ 0x6F,
};

static uint8_t extendedKey(uint8_t code)
{
    switch (code) {
        case 0x10: return 0x74; // previous track
        case 0x19: return 0x75; // next track
        case 0x1C: return 0x43; // Enter
        case 0x1D: return 0x63; // right Ctrl
        case 0x22: return 0x73; // play or pause
        case 0x24: return 0x72; // stop
        case 0x35: return 0x5C; // / on the keypad
        case 0x37: return 0x6D; // Print Screen
        case 0x38: return 0x65; // right Alt
        case 0x46: return 0x6E; // Break: Ctrl and Pause
        case 0x47: return 0x70; // Home
        case 0x48: return 0x4C;
        case 0x49: return 0x48; // Page Up
        case 0x4B: return 0x4F;
        case 0x4D: return 0x4E;
        case 0x4F: return 0x71; // End
        case 0x50: return 0x4D;
        case 0x51: return 0x49; // Page Down
        case 0x52: return 0x47; // Insert
        case 0x53: return 0x46; // Delete
        case 0x5B: return 0x66; // left Windows: left Amiga
        case 0x5C: return 0x67; // right Windows: right Amiga
        case 0x5D: return 0x67; // Menu, as many keyboards have no right Windows key
        default: return NO_KEY; // the Shift codes around Print Screen and the cursor keys among them
    }
}

uint8_t decodeKey(struct KeyDecoder* decoder, uint8_t byte)
{
    if (decoder->skip) {
        // Pause is E1 1D 45 E1 9D C5 when pressed, and nothing when let go.
        return --decoder->skip ? NO_KEY : 0x6E;
    }
    if (byte == 0xE1) {
        decoder->skip = 5;
        decoder->extended = 0;
        return NO_KEY;
    }
    if (byte == 0xE0) {
        decoder->extended = 1;
        return NO_KEY;
    }

    uint8_t code = byte & 0x7F, extended = decoder->extended;
    decoder->extended = 0;
    uint8_t key = extended ? extendedKey(code) : code < sizeof(plain) ? plain[code] : NO_KEY;

    return key == NO_KEY ? NO_KEY : key | (byte & KEY_UP);
}

int decodeMouse(struct MouseDecoder* decoder, uint8_t byte, struct MouseMove* move)
{
    // The first byte always has this bit. Without it a byte was lost, and this is not the first.
    if (!decoder->count && !(byte & 0x08)) {
        return 0;
    }

    decoder->packet[decoder->count++] = byte;
    if (decoder->count < decoder->size) {
        return 0;
    }
    decoder->count = 0;

    const uint8_t* p = decoder->packet;
    // Nine bits each, the sign in the first byte. With an overflow the value is of no use.
    move->x = p[0] & 0x40 ? 0 : (int16_t)(p[1] - (p[0] & 0x10 ? 256 : 0));
    move->y = p[0] & 0x80 ? 0 : (int16_t)((p[0] & 0x20 ? 256 : 0) - p[2]);
    move->buttons = p[0] & 7;
    move->wheel = 0;

    if (decoder->size == 4) {
        if (decoder->five) {
            move->wheel = (int16_t)(((p[3] & 0x0F) ^ 8) - 8);
            move->buttons |= p[3] & 0x10 ? MOUSE_FOURTH : 0; // the fifth has no meaning on the Amiga
        } else {
            move->wheel = (int8_t)p[3];
        }
    }

    return 1;
}

// SPDX-License-Identifier: MPL-2.0
// Runs on any computer: cc -Wall -Wextra -Iinclude/private tests/decode.c src/decode.c -o /tmp/t && /tmp/t
#include "decode.h"

#include <stdio.h>

static int failed;

#define CHECK(what) \
    do { \
        if (!(what)) { \
            printf("line %d: %s\n", __LINE__, #what); \
            ++failed; \
        } \
    } while (0)

static uint8_t key(struct KeyDecoder* d, const uint8_t* bytes, int count)
{
    uint8_t last = NO_KEY;
    for (int i = 0; i < count; ++i) {
        CHECK(last == NO_KEY); // only the last completes one
        last = decodeKey(d, bytes[i]);
    }
    return last;
}
#define KEY(...) key(&d, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static int packet(struct MouseDecoder* d, struct MouseMove* m, const uint8_t* bytes, int count)
{
    int done = 0;
    for (int i = 0; i < count; ++i) {
        CHECK(!done);
        done = decodeMouse(d, bytes[i], m);
    }
    return done;
}
#define PACKET(...) packet(&d, &m, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

int main(void)
{
    {
        struct KeyDecoder d = {0};
        CHECK(KEY(0x1E) == 0x20 && KEY(0x9E) == 0xA0); // A
        CHECK(KEY(0x01) == 0x45 && KEY(0x29) == 0x00 && KEY(0xA9) == 0x80);
        CHECK(KEY(0xE0, 0x48) == 0x4C && KEY(0xE0, 0xC8) == 0xCC); // up
        CHECK(KEY(0x48) == 0x3E); // 8 on the keypad
        CHECK(KEY(0xE0, 0x5B) == 0x66 && KEY(0xE0, 0xDB) == 0xE6);
        CHECK(KEY(0xE0, 0x2A) == NO_KEY && KEY(0xE0, 0x37) == 0x6D); // Print Screen's two
        CHECK(KEY(0xE1, 0x1D, 0x45, 0xE1, 0x9D, 0xC5) == 0x6E);
        CHECK(KEY(0x1E) == 0x20); // and it is over
        CHECK(KEY(0xFA) == NO_KEY && KEY(0xFE) == NO_KEY && KEY(0x7F) == NO_KEY && KEY(0x59) == NO_KEY);

        // No two keys of the main block are one on the Amiga.
        int seen[128] = {0};
        for (int c = 0; c < 0x59; ++c) {
            uint8_t k = decodeKey(&d, c);
            if (k != NO_KEY) {
                CHECK(!(k & KEY_UP) && !seen[k]);
                seen[k & 127] = 1;
            }
        }
    }
    {
        struct MouseDecoder d = {.size = 3};
        struct MouseMove m;
        CHECK(PACKET(0x08, 5, 3) && m.x == 5 && m.y == -3 && !m.buttons && !m.wheel);
        CHECK(PACKET(0x39, 0xFB, 0xFD) && m.x == -5 && m.y == 3 && m.buttons == MOUSE_LEFT);
        CHECK(PACKET(0x18, 0, 0) && m.x == -256);
        CHECK(PACKET(0xCE, 9, 9) && !m.x && !m.y && m.buttons == (MOUSE_RIGHT | MOUSE_MIDDLE));
        CHECK(!decodeMouse(&d, 0x05, &m) && !d.count); // not a first byte
        CHECK(PACKET(0x08, 1, 0) && m.x == 1);
    }
    {
        struct MouseDecoder d = {.size = 4};
        struct MouseMove m;
        CHECK(PACKET(0x08, 0, 0, 1) && m.wheel == 1);
        CHECK(PACKET(0x08, 0, 0, 0xFF) && m.wheel == -1);
        d.five = 1;
        CHECK(PACKET(0x08, 0, 0, 0x1F) && m.wheel == -1 && m.buttons == MOUSE_FOURTH);
        CHECK(PACKET(0x08, 0, 0, 0x21) && m.wheel == 1 && !m.buttons);
    }
    puts(failed ? "FAILED" : "all pass");
    return failed != 0;
}

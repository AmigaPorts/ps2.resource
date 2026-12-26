/* SPDX-License-Identifier: MPL-2.0 */
#include "ps2.h"

#include <devices/input.h>
#include <devices/inputevent.h>

#define __NOLIBBASE__
#include <proto/exec.h>

// The NewMouse standard of 1999, for the wheel and a fourth button. AmigaOS 3.2 takes the wheel from
// these raw key codes, and has them in <libraries/keymap.h>. Other programs wait for the class. There
// is no code for a fifth button.
#ifndef IECLASS_NEWMOUSE
#define IECLASS_NEWMOUSE 0x16
#endif
#define WHEEL_UP 0x7A
#define WHEEL_DOWN 0x7B
#define FOURTH_BUTTON 0x7E

#define CAPS_LOCK 0x62
#define CTRL 0x63
#define LEFT_AMIGA 0x66
#define RIGHT_AMIGA 0x67

// More is a bad packet.
#define MOST_NOTCHES 16

// Commands for the keyboard, and its answers.
#define SET_LIGHTS 0xED
#define TAKEN 0xFA
#define AGAIN 0xFE
#define CAPS_LIGHT 0x04

// IND_ADDEVENT also has input.device repeat keys, and tell those who ask it what is held, as the boot menu does.
static void send(struct Ps2* ps2, struct InputEvent* event)
{
    struct ExecBase* SysBase = ps2->exec_base;
    BOOL add = ps2->add_event && (event->ie_Class == IECLASS_RAWMOUSE || event->ie_Class == IECLASS_RAWKEY);

    // A wheel is not held.
    add = add && !(event->ie_Class == IECLASS_RAWKEY && (event->ie_Code & ~IECODE_UP_PREFIX) >= WHEEL_UP);
    ps2->input->io_Command = add ? IND_ADDEVENT : IND_WRITEEVENT;
    ps2->input->io_Flags = 0;
    ps2->input->io_Length = sizeof(*event);
    ps2->input->io_Data = event;
    DoIO((struct IORequest*)ps2->input);
}

static BOOL isDown(struct Ps2* ps2, UBYTE key)
{
    return (ps2->down[key >> 5] >> (key & 31)) & 1;
}

static UWORD qualifierOf(UBYTE key)
{
    // From 0x60 on, in the order of the qualifiers' bits.
    return key >= 0x60 && key <= RIGHT_AMIGA ? 1 << (key - 0x60) : 0;
}

static BOOL isKeypad(UBYTE key)
{
    switch (key) {
        case 0x0F: case 0x1D: case 0x1E: case 0x1F: case 0x2D: case 0x2E: case 0x2F: case 0x3C:
        case 0x3D: case 0x3E: case 0x3F: case 0x43: case 0x4A: case 0x5A: case 0x5B: case 0x5C:
        case 0x5D: case 0x5E:
            return TRUE;
        default:
            return FALSE;
    }
}

static void sendKey(struct Ps2* ps2, UBYTE code, UWORD more)
{
    struct InputEvent event = {0};
    UBYTE key = code & ~IECODE_UP_PREFIX;

    event.ie_Class = IECLASS_RAWKEY;
    event.ie_Code = code;
    event.ie_Qualifier = ps2->qualifiers | ps2->buttons | more | (isKeypad(key) ? IEQUALIFIER_NUMERICPAD : 0);
    // The two keys before, for accents made of two or three.
    event.ie_Prev1DownCode = ps2->before[0] >> 8;
    event.ie_Prev1DownQual = ps2->before[0];
    event.ie_Prev2DownCode = ps2->before[1] >> 8;
    event.ie_Prev2DownQual = ps2->before[1];

    if (!(code & IECODE_UP_PREFIX) && !qualifierOf(key)) {
        ps2->before[1] = ps2->before[0];
        ps2->before[0] = (UWORD)(key << 8) | (event.ie_Qualifier & 0xFF);
    }
    send(ps2, &event);
}

static void setLights(struct Ps2* ps2)
{
    if (writeData(ps2, SET_LIGHTS)) {
        ps2->lights_state = LIGHTS_COMMAND;
    }
}

static void keyboardByte(struct Ps2* ps2, UBYTE byte)
{
    struct ExecBase* SysBase = ps2->exec_base;

    if (ps2->lights_state != LIGHTS_IDLE && (byte == TAKEN || byte == AGAIN)) {
        BOOL more = byte == TAKEN && ps2->lights_state == LIGHTS_COMMAND
            && writeData(ps2, ps2->caps_lock ? CAPS_LIGHT : 0);

        ps2->lights_state = more ? LIGHTS_VALUE : LIGHTS_IDLE;
        return;
    }

    UBYTE code = decodeKey(&ps2->keys, byte);

    if (code == NO_KEY) {
        return;
    }

    UBYTE key = code & ~KEY_UP;
    BOOL up = (code & KEY_UP) != 0, was_down = isDown(ps2, key);
    ULONG bit = 1UL << (key & 31);

    if (up) {
        ps2->down[key >> 5] &= ~bit;
    } else {
        ps2->down[key >> 5] |= bit;
    }

    if (key == CAPS_LOCK) {
        // On the Amiga this key is down for as long as the light is on.
        if (!up && !was_down) {
            ps2->caps_lock = !ps2->caps_lock;
            ps2->qualifiers ^= IEQUALIFIER_CAPSLOCK;
            sendKey(ps2, CAPS_LOCK | (ps2->caps_lock ? 0 : IECODE_UP_PREFIX), 0);
            setLights(ps2);
        }
        return;
    }
    if (up && !was_down) {
        return;
    }
    if (!up && was_down) {
        // The keyboard's own repeat.
        if (!ps2->add_event && !qualifierOf(key)) {
            sendKey(ps2, code, IEQUALIFIER_REPEAT);
        }
        return;
    }

    if (up) {
        ps2->qualifiers &= ~qualifierOf(key);
    } else {
        ps2->qualifiers |= qualifierOf(key);
    }
    if (isDown(ps2, CTRL) && isDown(ps2, LEFT_AMIGA) && isDown(ps2, RIGHT_AMIGA)) {
        ColdReboot();
    }
    sendKey(ps2, code, 0);

    // Nothing says that Pause is let go.
    if (key == 0x6E && !up) {
        ps2->down[key >> 5] &= ~bit;
        sendKey(ps2, code | IECODE_UP_PREFIX, 0);
    }
}

static void sendMouse(struct Ps2* ps2, UWORD code, WORD x, WORD y)
{
    struct InputEvent event = {0};

    event.ie_Class = IECLASS_RAWMOUSE;
    event.ie_Code = code;
    event.ie_Qualifier = ps2->qualifiers | ps2->buttons | IEQUALIFIER_RELATIVEMOUSE;
    event.ie_X = x;
    event.ie_Y = y;
    send(ps2, &event);
}

// As a raw key and with the NewMouse class, one after the other.
static void sendNewMouse(struct Ps2* ps2, UBYTE code)
{
    static const UBYTE classes[] = {IECLASS_RAWKEY, IECLASS_NEWMOUSE};

    for (ULONG i = 0; i < sizeof(classes); ++i) {
        struct InputEvent event = {0};

        event.ie_Class = classes[i];
        event.ie_Code = code;
        event.ie_Qualifier = ps2->qualifiers | ps2->buttons;
        send(ps2, &event);
    }
}

void setButtons(struct Ps2* ps2, UBYTE held)
{
    static const struct {
        UBYTE button, code;
        UWORD qualifier;
    } buttons[] = {
        {MOUSE_LEFT, IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON},
        {MOUSE_RIGHT, IECODE_RBUTTON, IEQUALIFIER_RBUTTON},
        {MOUSE_MIDDLE, IECODE_MBUTTON, IEQUALIFIER_MIDBUTTON},
    };

    for (ULONG i = 0; i < sizeof(buttons) / sizeof(*buttons); ++i) {
        BOOL now = (held & buttons[i].button) != 0;

        if (now != ((ps2->buttons & buttons[i].qualifier) != 0)) {
            ps2->buttons ^= buttons[i].qualifier;
            sendMouse(ps2, buttons[i].code | (now ? 0 : IECODE_UP_PREFIX), 0, 0);
        }
    }

    BOOL fourth = (held & MOUSE_FOURTH) != 0;

    if (fourth != ps2->fourth) {
        ps2->fourth = fourth;
        sendNewMouse(ps2, FOURTH_BUTTON | (fourth ? 0 : IECODE_UP_PREFIX));
    }
}

static void mouseByte(struct Ps2* ps2, UBYTE byte)
{
    struct MouseMove move;

    if (!decodeMouse(&ps2->pointer, byte, &move)) {
        return;
    }
    if (move.x || move.y) {
        sendMouse(ps2, IECODE_NOBUTTON, move.x, move.y);
    }
    setButtons(ps2, move.buttons);

    WORD notches = move.wheel < 0 ? -move.wheel : move.wheel;

    if (notches && notches <= MOST_NOTCHES) {
        UBYTE code = move.wheel < 0 ? WHEEL_UP : WHEEL_DOWN;

        while (notches--) {
            sendNewMouse(ps2, code);
        }
        sendNewMouse(ps2, code | IECODE_UP_PREFIX);
    }
}

void handleByte(struct Ps2* ps2, UWORD entry)
{
    if (entry >> 8) {
        mouseByte(ps2, entry);
    } else {
        keyboardByte(ps2, entry);
    }
}

/* SPDX-License-Identifier: MPL-2.0 */
#include "ps2.h"

// Of the status port.
#define BYTE_WAITS 0x01
#define BUSY 0x02

// Commands for the controller.
#define READ_CONFIG 0x20
#define WRITE_CONFIG 0x60
#define MOUSE_OFF 0xA7
#define MOUSE_ON 0xA8
#define KEYBOARD_OFF 0xAD
#define KEYBOARD_ON 0xAE
#define TO_MOUSE 0xD4

// The configuration byte.
#define KEYBOARD_INTERRUPT 0x01
#define MOUSE_INTERRUPT 0x02
#define KEYBOARD_STOPPED 0x10
#define MOUSE_STOPPED 0x20
#define TRANSLATE 0x40 // the keyboard's codes to set 1

// Commands for the devices, and their answers.
#define GET_STATUS 0xE9 // three bytes, the buttons in the first
#define GET_ID 0xF2
#define SET_RATE 0xF3
#define START_SENDING 0xF4
#define SET_DEFAULTS 0xF6
#define TAKEN 0xFA

#define NOTHING -1

static BOOL waitFor(struct Ps2* ps2, UBYTE mask, UBYTE value)
{
    volatile UBYTE* status = ps2->hardware.status;

    // Reading a port takes about 1 us on a PC, and longer in a virtual machine. A device
    // answers within 25 ms.
    for (ULONG i = 0; i < 60000; ++i) {
        UBYTE now = *status;

        if (now != 0xFF && (now & mask) == value) {
            return TRUE;
        }
    }

    return FALSE;
}

static BOOL command(struct Ps2* ps2, UBYTE value)
{
    if (!waitFor(ps2, BUSY, 0)) {
        return FALSE;
    }
    *ps2->hardware.status = value;

    return TRUE;
}

BOOL writeData(struct Ps2* ps2, UBYTE value)
{
    if (!waitFor(ps2, BUSY, 0)) {
        return FALSE;
    }
    *ps2->hardware.data = value;

    return TRUE;
}

static WORD readData(struct Ps2* ps2)
{
    return waitFor(ps2, BYTE_WAITS, BYTE_WAITS) ? *ps2->hardware.data : NOTHING;
}

static void drain(struct Ps2* ps2)
{
    for (ULONG i = 0; i < 64 && (*ps2->hardware.status & BYTE_WAITS); ++i) {
        (void)*ps2->hardware.data;
    }
}

static BOOL setConfig(struct Ps2* ps2, UBYTE set, UBYTE clear)
{
    if (!command(ps2, READ_CONFIG)) {
        return FALSE;
    }
    WORD config = readData(ps2);

    return config != NOTHING && command(ps2, WRITE_CONFIG) && writeData(ps2, (config & ~clear) | set);
}

// Send `value` to a device, which answers that it has taken it.
static BOOL tell(struct Ps2* ps2, BOOL mouse, UBYTE value)
{
    if ((mouse && !command(ps2, TO_MOUSE)) || !writeData(ps2, value)) {
        return FALSE;
    }
    // Something that it sent before may still come first.
    for (ULONG i = 0; i < 8; ++i) {
        WORD answer = readData(ps2);

        if (answer == TAKEN) {
            return TRUE;
        }
        if (answer == NOTHING) {
            break;
        }
    }

    return FALSE;
}

static BOOL setRate(struct Ps2* ps2, UBYTE rate)
{
    return tell(ps2, TRUE, SET_RATE) && tell(ps2, TRUE, rate);
}

// Setting these three rates, one after the other, has a mouse with more to say do so. It then has another ID.
static WORD ask(struct Ps2* ps2, UBYTE first, UBYTE second, UBYTE third)
{
    if (!setRate(ps2, first) || !setRate(ps2, second) || !setRate(ps2, third) || !tell(ps2, TRUE, GET_ID)) {
        return NOTHING;
    }

    return readData(ps2);
}

static BOOL startMouse(struct Ps2* ps2)
{
    if (!command(ps2, MOUSE_ON) || !tell(ps2, TRUE, SET_DEFAULTS)) {
        return FALSE;
    }

    WORD id = ask(ps2, 200, 100, 80);

    if (id == 3) {
        id = ask(ps2, 200, 200, 80) == 4 ? 4 : 3;
    }
    ps2->pointer.size = id == 3 || id == 4 ? 4 : 3;
    ps2->pointer.five = id == 4;
    debugLog(ps2->exec_base, "mouse, ID", id);

    // It says nothing of a button that is held since before, as for the boot menu.
    if (tell(ps2, TRUE, GET_STATUS)) {
        WORD status = readData(ps2);

        if (status != NOTHING && readData(ps2) != NOTHING && readData(ps2) != NOTHING) {
            ps2->held = (status & 4 ? MOUSE_LEFT : 0) | (status & 1 ? MOUSE_RIGHT : 0)
                | (status & 2 ? MOUSE_MIDDLE : 0);
        }
    }

    return setRate(ps2, 100) && tell(ps2, TRUE, START_SENDING);
}

BOOL startController(struct Ps2* ps2)
{
    // Nothing of the devices' is to come between the controller's own answers. Some controllers take no command
    // while a byte waits.
    drain(ps2);
    if (!command(ps2, KEYBOARD_OFF)) {
        return FALSE;
    }
    drain(ps2);
    if (!command(ps2, MOUSE_OFF)) {
        return FALSE;
    }
    drain(ps2);

    if (!setConfig(ps2, TRANSLATE, KEYBOARD_INTERRUPT | MOUSE_INTERRUPT)) {
        return FALSE;
    }
    if (ps2->hardware.mouse) {
        ps2->has_mouse = startMouse(ps2);
        // Not one that is there but did not answer as it should: its bytes would have no meaning.
        command(ps2, MOUSE_OFF);
    }
    if (!command(ps2, KEYBOARD_ON)) {
        return FALSE;
    }
    // A keyboard that does not answer may be plugged in later.
    if (!tell(ps2, FALSE, START_SENDING)) {
        debugLog(ps2->exec_base, "the keyboard does not answer", 0);
    }

    return TRUE;
}

void enableInterrupts(struct Ps2* ps2)
{
    drain(ps2);
    command(ps2, KEYBOARD_OFF);
    drain(ps2);
    setConfig(ps2, TRANSLATE | KEYBOARD_INTERRUPT | (ps2->has_mouse ? MOUSE_INTERRUPT : 0),
        KEYBOARD_STOPPED | (ps2->has_mouse ? MOUSE_STOPPED : 0));
}

void stopController(struct Ps2* ps2)
{
    drain(ps2);
    command(ps2, KEYBOARD_OFF);
    drain(ps2);
    command(ps2, MOUSE_OFF);
    drain(ps2);
    setConfig(ps2, 0, KEYBOARD_INTERRUPT | MOUSE_INTERRUPT);
}

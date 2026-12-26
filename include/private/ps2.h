/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/tasks.h>
#include <exec/io.h>

#include "decode.h"

struct Library;

// What the device tree says about the controller.
struct Hardware {
    volatile UBYTE* data;
    volatile UBYTE* status; // written: command
    APTR keyboard, mouse;   // their nodes; the mouse's may be missing
};

#define RING_SIZE 512 // a power of 2

struct Ps2 {
    struct Library resource;
    struct ExecBase* exec_base;
    APTR tree;
    struct Library* interrupts; // interrupt.library, where there is one
    struct Hardware hardware;

    struct Interrupt servers[2];
    ULONG irqs[2];
    BOOL on_int2, serving;

    // The interrupt server writes, the task reads. Each entry: TRUE for the mouse, and the byte.
    volatile UWORD head, tail;
    UWORD ring[RING_SIZE];
    ULONG lost;
    ULONG signal;
    struct Task* starter; // waits for `started`
    ULONG started;

    struct KeyDecoder keys;
    struct MouseDecoder pointer;
    UWORD qualifiers;    // held keys, for all events
    UWORD buttons;       // held mouse buttons, as qualifiers
    ULONG down[4];       // held keys, one bit for each raw key code
    UWORD before[2];     // the last keys pressed: code and qualifiers
    BOOL caps_lock, fourth;
    UBYTE lights_state;  // LIGHTS_...

    BOOL has_mouse;
    BOOL add_event;      // input.device has IND_ADDEVENT
    UBYTE held;          // mouse buttons at the start, MOUSE_...
    struct IOStdReq* input;
    APTR previous_cold_reboot;

    struct Task task;
    ULONG stack[2048];
};

enum { LIGHTS_IDLE, LIGHTS_COMMAND, LIGHTS_VALUE };

extern const char resourceName[];
extern const char resourceId[];
extern const UBYTE rom_end;

APTR initResource(ULONG seglist asm("a0"), struct ExecBase* SysBase asm("a6"));

// devicetree.c
BOOL findHardware(APTR DeviceTreeBase, struct Hardware* hardware);
BOOL findInterrupt(struct Ps2* ps2, APTR node, ULONG* irq, BOOL* edge, BOOL* active_low);
BOOL hasProperty(APTR DeviceTreeBase, APTR node, CONST_STRPTR name);

// controller.c. All of it with the controller's interrupts off.
BOOL startController(struct Ps2* ps2);
void enableInterrupts(struct Ps2* ps2);
void stopController(struct Ps2* ps2);
BOOL writeData(struct Ps2* ps2, UBYTE value);

// interrupt.c
BOOL addServers(struct Ps2* ps2);
void removeServers(struct Ps2* ps2);
void startServing(struct Ps2* ps2);

// events.c
void handleByte(struct Ps2* ps2, UWORD entry);
void setButtons(struct Ps2* ps2, UBYTE buttons);

#ifdef PS2_DEBUG
void debugLog(struct ExecBase* SysBase, const char* text, ULONG value);
#else
static inline void debugLog(struct ExecBase* SysBase, const char* text, ULONG value)
{
    (void)SysBase, (void)text, (void)value;
}
#endif

/* SPDX-License-Identifier: MPL-2.0 */
#include "ps2.h"

#include <libraries/interrupt.h>

#define __NOLIBBASE__
#include <proto/devicetree.h>
#include <proto/exec.h>
#include <proto/interrupt.h>

BOOL hasProperty(APTR DeviceTreeBase, APTR node, CONST_STRPTR name)
{
    return DT_FindProperty(node, name) != NULL;
}

// Whether one of the names in `property`, each with a 0 at its end, is that of such a device.
static BOOL hasName(APTR DeviceTreeBase, APTR node, CONST_STRPTR property, BOOL (*wanted)(CONST_STRPTR))
{
    APTR found = DT_FindProperty(node, property);
    if (!found) {
        return FALSE;
    }

    CONST_STRPTR text = DT_GetPropValue(found);
    ULONG length = DT_GetPropLen(found);

    // Those are of seven characters.
    for (ULONG at = 0; text && at + 8 <= length;) {
        if (!text[at + 7] && wanted(text + at)) {
            return TRUE;
        }
        while (at < length && text[at++]) { }
    }

    return FALSE;
}

static BOOL isPnp(CONST_STRPTR name)
{
    return name[0] == 'P' && name[1] == 'N' && name[2] == 'P' && name[3] == '0';
}

// PNP0300 to PNP03FF are keyboards. PNP0320 and up are the same with keys for a language.
static BOOL isKeyboard(CONST_STRPTR name)
{
    return isPnp(name) && name[4] == '3';
}

// These of PNP0F00 to PNP0FFF are on a PS/2 port, and others on serial ports and such.
static BOOL isMouse(CONST_STRPTR name)
{
    static const char last[][2] = {{'0', '3'}, {'0', 'E'}, {'1', '2'}, {'1', '3'}};

    if (!isPnp(name) || name[4] != 'F') {
        return FALSE;
    }
    for (ULONG i = 0; i < sizeof(last) / sizeof(*last); ++i) {
        if (name[5] == last[i][0] && name[6] == last[i][1]) {
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL isThere(APTR DeviceTreeBase, APTR node)
{
    APTR status = DT_FindProperty(node, "status");
    CONST_STRPTR text = status && DT_GetPropLen(status) ? DT_GetPropValue(status) : NULL;

    return !text || text[0] == 'o'; // okay
}

static void look(APTR DeviceTreeBase, APTR node, ULONG depth, struct Hardware* hardware)
{
    for (APTR child = NULL; (child = DT_GetChild(node, child));) {
        if (isThere(DeviceTreeBase, child)) {
            APTR reg = DT_FindProperty(child, "reg");

            // The data port, and the one for status and commands.
            if (!hardware->keyboard && reg && DT_GetPropLen(reg) >= 16
                && (hasName(DeviceTreeBase, child, "acpi,hid", isKeyboard)
                    || hasName(DeviceTreeBase, child, "acpi,cid", isKeyboard))) {
                const ULONG* cells = DT_GetPropValue(reg);

                hardware->keyboard = child;
                hardware->data = (volatile UBYTE*)cells[0];
                hardware->status = (volatile UBYTE*)cells[2];
            }
            if (!hardware->mouse
                && (hasName(DeviceTreeBase, child, "acpi,hid", isMouse)
                    || hasName(DeviceTreeBase, child, "acpi,cid", isMouse))) {
                hardware->mouse = child;
            }
        }
        if (depth) {
            look(DeviceTreeBase, child, depth - 1, hardware);
        }
    }
}

BOOL findHardware(APTR DeviceTreeBase, struct Hardware* hardware)
{
    APTR root = DT_OpenKey("/");

    if (root) {
        look(DeviceTreeBase, root, 16, hardware);
    }

    return hardware->keyboard && hardware->data && hardware->status;
}

static APTR findHandle(APTR DeviceTreeBase, APTR node, ULONG handle, ULONG depth)
{
    for (APTR child = NULL; (child = DT_GetChild(node, child));) {
        APTR property = DT_FindProperty(child, "phandle");

        if (property && DT_GetPropLen(property) == 4 && *(const ULONG*)DT_GetPropValue(property) == handle) {
            return child;
        }
        APTR found = depth ? findHandle(DeviceTreeBase, child, handle, depth - 1) : NULL;
        if (found) {
            return found;
        }
    }

    return NULL;
}

// The first interrupt of `node`, as interrupt.library knows it.
BOOL findInterrupt(struct Ps2* ps2, APTR node, ULONG* irq, BOOL* edge, BOOL* active_low)
{
    APTR DeviceTreeBase = ps2->tree;
    struct Library* InterruptBase = ps2->interrupts;
    APTR property = DT_FindProperty(node, "interrupts-extended");

    if (!property || DT_GetPropLen(property) < 8) {
        return FALSE;
    }

    const ULONG* cells = DT_GetPropValue(property);
    APTR root = DT_OpenKey("/");
    APTR controller = root ? findHandle(DeviceTreeBase, root, cells[0], 16) : NULL;
    APTR size = controller ? DT_FindProperty(controller, "#interrupt-cells") : NULL;

    if (!size || DT_GetPropLen(size) != 4) {
        return FALSE;
    }

    ULONG count = *(const ULONG*)DT_GetPropValue(size);
    struct InterruptRoute route = {0};

    if (count >= DT_GetPropLen(property) / 4
        || ResolveInterrupt(controller, (const UBYTE*)&cells[1], count, &route) != 0) {
        return FALSE;
    }

    *irq = route.irq;
    *edge = route.edge;
    *active_low = route.active_low;

    return TRUE;
}

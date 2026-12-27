/* SPDX-License-Identifier: MPL-2.0 */
#include "ps2.h"

#include <hardware/intbits.h>

#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/interrupt.h>

#define BYTE_WAITS 0x01
#define FROM_MOUSE 0x20

#define INTERRUPT_LIBRARY_VERSION 1

// Take what waits. An interrupt that comes on an edge does not come again for a byte that is left. Both
// servers do this for both devices, as the bytes come one after the other whoever they are from.
static ULONG __attribute__((used)) serve(struct Ps2* ps2 asm("a1"))
{
    struct ExecBase* SysBase = ps2->exec_base;
    ULONG taken = 0;

    if (!ps2->serving) {
        return 0;
    }
    for (UBYTE status; taken < 32 && (status = *ps2->hardware.status) != 0xFF && (status & BYTE_WAITS); ++taken) {
        UWORD entry = *ps2->hardware.data | (status & FROM_MOUSE ? 0x100 : 0);
        UWORD next = (ps2->head + 1) % RING_SIZE;

        if (next == ps2->tail) {
            ++ps2->lost;
        } else {
            ps2->ring[ps2->head] = entry;
            ps2->head = next;
        }
    }
    if (taken) {
        Signal(&ps2->task, ps2->signal);
    }

    // The line may be another device's as well.
    return 0;
}

// Exec looks at the zero flag, not at D0.
void serverEntry(void);
__asm__(".text\n"
        "\t.even\n"
        "_serverEntry:\n"
        "\tjsr _serve\n"
        "\ttst.l %d0\n"
        "\trts\n");

// From here on the servers take the bytes; before, they are answers for the task. One that came in between has
// had its interrupt already.
void startServing(struct Ps2* ps2)
{
    struct ExecBase* SysBase = ps2->exec_base;

    Disable();
    ps2->serving = TRUE;
    serve(ps2);
    Enable();
}

BOOL addServers(struct Ps2* ps2)
{
    struct ExecBase* SysBase = ps2->exec_base;
    struct Library* InterruptBase;
    APTR nodes[2] = {ps2->hardware.keyboard, ps2->has_mouse ? ps2->hardware.mouse : NULL};

    for (ULONG i = 0; i < 2; ++i) {
        ps2->servers[i].is_Node.ln_Type = NT_INTERRUPT;
        ps2->servers[i].is_Node.ln_Name = (char*)resourceName;
        ps2->servers[i].is_Data = ps2;
        ps2->servers[i].is_Code = (void (*)())serverEntry;
    }
    // m68k-machine: both are the Amiga's INT2, by way of the PCI bridge.
    if (hasProperty(ps2->tree, nodes[0], "m68k,int2")) {
        AddIntServer(INTB_PORTS, &ps2->servers[0]);
        ps2->on_int2 = TRUE;

        return TRUE;
    }

    // Emu68 for PCs: each its own, at the I/O APIC.
    ps2->interrupts = InterruptBase = OpenLibrary("interrupt.library", INTERRUPT_LIBRARY_VERSION);
    if (!InterruptBase) {
        return FALSE;
    }
    // Version 2 has other calls, and fewer; OpenLibrary() takes any version that is not too old.
    if (InterruptBase->lib_Version != INTERRUPT_LIBRARY_VERSION) {
        debugLog(SysBase, "cannot use interrupt.library version", InterruptBase->lib_Version);
        CloseLibrary(InterruptBase);
        ps2->interrupts = NULL;
        return FALSE;
    }
    for (ULONG i = 0; i < 2 && nodes[i]; ++i) {
        ULONG irq;
        BOOL edge, low;

        if (!findInterrupt(ps2, nodes[i], &irq, &edge, &low)
            || SetIntPolarity(irq, low) != 0
            || AddIntServerEx(irq, 0, edge, &ps2->servers[i]) != 0) {
            debugLog(SysBase, "no interrupt for device", i);
            if (!i) {
                return FALSE;
            }
            ps2->has_mouse = FALSE;
            break;
        }
        ps2->irqs[i] = irq + 1; // 0: none
    }

    return TRUE;
}

void removeServers(struct Ps2* ps2)
{
    struct ExecBase* SysBase = ps2->exec_base;
    struct Library* InterruptBase = ps2->interrupts;

    ps2->serving = FALSE;
    if (ps2->on_int2) {
        RemIntServer(INTB_PORTS, &ps2->servers[0]);
        ps2->on_int2 = FALSE;
    }
    for (ULONG i = 0; i < 2; ++i) {
        if (ps2->irqs[i]) {
            RemIntServerEx(ps2->irqs[i] - 1, &ps2->servers[i]);
            ps2->irqs[i] = 0;
        }
    }
}

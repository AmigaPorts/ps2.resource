/* SPDX-License-Identifier: MPL-2.0 */
#include "ps2.h"

#include <exec/memory.h>
#include <exec/resident.h>

#define __NOLIBBASE__
#include <proto/exec.h>

// This is no Shell command. The linker keeps this first.
LONG __attribute__((used, section(".text.entry"))) doNotExecute(void)
{
    return -1;
}

const char resourceName[] = LIBRARY_NAME;
const char resourceId[] = VERSION_STRING;

const struct Resident RomTag __attribute__((used, aligned(2))) = {
    RTC_MATCHWORD,
    (struct Resident*)&RomTag,
    (APTR)&rom_end,
    RTF_COLDSTART,
    LIBRARY_VERSION,
    NT_RESOURCE,
    -45, // after input.device and intuition.library, before the boot menu
    (APTR)resourceName,
    (APTR)resourceId,
    (APTR)initResource
};

#ifdef PS2_DEBUG
static void put(struct ExecBase* SysBase, UBYTE c)
{
    // RawPutChar()
    register struct ExecBase* a6 asm("a6") = SysBase;
    register ULONG d0 asm("d0") = c;
    __asm__ volatile("jsr a6@(-516)" : "+d"(d0) : "a"(a6) : "d1", "a0", "a1", "cc", "memory");
}

void debugLog(struct ExecBase* SysBase, const char* text, ULONG value)
{
    for (const char* c = "[ps2] "; *c; ++c) {
        put(SysBase, *c);
    }
    while (*text) {
        put(SysBase, *text++);
    }
    put(SysBase, ' ');
    for (WORD shift = 28; shift >= 0; shift -= 4) {
        put(SysBase, "0123456789abcdef"[(value >> shift) & 15]);
    }
    put(SysBase, '\n');
}
#endif

static void coldReboot(struct ExecBase* SysBase asm("a6"))
{
    Forbid();
    struct Ps2* ps2 = (void*)FindName(&SysBase->ResourceList, (STRPTR)resourceName);

    // Whoever starts next finds nothing half sent.
    ps2->serving = FALSE;
    stopController(ps2);

    void (*previous)(struct ExecBase* asm("a6")) = ps2->previous_cold_reboot;
    previous(SysBase);
    Permit();
}

static BOOL start(struct Ps2* ps2)
{
    struct ExecBase* SysBase = ps2->exec_base;
    struct MsgPort* port = CreateMsgPort();

    ps2->input = port ? CreateIORequest(port, sizeof(*ps2->input)) : NULL;
    if (!ps2->input || OpenDevice("input.device", 0, (struct IORequest*)ps2->input, 0)) {
        debugLog(SysBase, "no input.device", 0);
        return FALSE;
    }
    ps2->repeats = ps2->input->io_Device->dd_Library.lib_Version >= 47;

    BYTE bit = AllocSignal(-1);

    if (bit < 0) {
        return FALSE;
    }
    ps2->signal = 1UL << bit;

    if (!startController(ps2)) {
        debugLog(SysBase, "the controller does not answer", 0);
        return FALSE;
    }
    if (!addServers(ps2)) {
        removeServers(ps2);
        stopController(ps2);
        return FALSE;
    }

    Forbid();
    ps2->previous_cold_reboot = SetFunction(&SysBase->LibNode, -726, (APTR)coldReboot);
    Permit();
    enableInterrupts(ps2);
    startServing(ps2);
    debugLog(SysBase, ps2->has_mouse ? "keyboard and mouse at" : "keyboard at", (ULONG)ps2->hardware.data);

    return TRUE;
}

// The controller needs time, and input.device a task to answer. So nobody waits for this at the start.
static void task(void)
{
    struct ExecBase* SysBase = *(struct ExecBase**)4;
    struct Ps2* ps2 = FindTask(NULL)->tc_UserData;

    if (!start(ps2)) {
        Wait(0); // for ever
    }
    for (;;) {
        Wait(ps2->signal);
        while (ps2->tail != ps2->head) {
            UWORD entry = ps2->ring[ps2->tail];

            ps2->tail = (ps2->tail + 1) % RING_SIZE;
            handleByte(ps2, entry);
        }
    }
}

APTR initResource(ULONG seglist asm("a0"), struct ExecBase* SysBase asm("a6"))
{
    (void)seglist;

    APTR DeviceTreeBase = OpenResource("devicetree.resource");
    struct Hardware hardware = {0};

    if (OpenResource(resourceName) || !DeviceTreeBase || !findHardware(DeviceTreeBase, &hardware)) {
        return NULL; // no such controller, or it is not the Amiga's
    }

    struct Ps2* ps2 = AllocMem(sizeof(*ps2), MEMF_PUBLIC | MEMF_CLEAR);

    if (!ps2) {
        return NULL;
    }

    ps2->exec_base = SysBase;
    ps2->tree = DeviceTreeBase;
    ps2->hardware = hardware;
    ps2->resource.lib_Node.ln_Name = (char*)resourceName;
    ps2->resource.lib_Node.ln_Type = NT_RESOURCE;
    ps2->resource.lib_Version = LIBRARY_VERSION;
    ps2->resource.lib_Revision = LIBRARY_REVISION;
    ps2->resource.lib_IdString = (APTR)resourceId;
    AddResource(ps2);

    ps2->task.tc_UserData = ps2;
    ps2->task.tc_Node.ln_Name = (char*)resourceName;
    ps2->task.tc_Node.ln_Type = NT_TASK;
    ps2->task.tc_Node.ln_Pri = 20; // as input.device's
    ps2->task.tc_SPLower = ps2->stack;
    ps2->task.tc_SPUpper = (UBYTE*)ps2->stack + sizeof(ps2->stack);
    ps2->task.tc_SPReg = ps2->task.tc_SPUpper;
    ps2->task.tc_MemEntry.lh_Head = (struct Node*)&ps2->task.tc_MemEntry.lh_Tail;
    ps2->task.tc_MemEntry.lh_TailPred = (struct Node*)&ps2->task.tc_MemEntry.lh_Head;
    AddTask(&ps2->task, (APTR)task, NULL);

    return ps2;
}

/* SPDX-License-Identifier: MPL-2.0 */
// EventLog FILE [SECONDS [SERIAL]]: writes down what goes through input.device, until F10
// is let go or the time is over. One line for each event: class, code, qualifiers, x and y.
#include <devices/input.h>
#include <devices/inputevent.h>
#include <exec/interrupts.h>
#include <stdio.h>
#include <stdlib.h>

#include <proto/dos.h>
#include <proto/exec.h>

#define MOST 4096

static struct {
    UBYTE class, code;
    UWORD qualifier;
    WORD x, y;
} events[MOST];
static volatile ULONG count;
static volatile BOOL over;

static struct InputEvent* __attribute__((used)) handler(struct InputEvent* list asm("a0"), APTR data asm("a1"))
{
    (void)data;
    for (struct InputEvent* e = list; e; e = e->ie_NextEvent) {
        if (e->ie_Class == IECLASS_TIMER || count == MOST) {
            continue;
        }
        events[count].class = e->ie_Class;
        events[count].code = e->ie_Code;
        events[count].qualifier = e->ie_Qualifier;
        events[count].x = e->ie_X;
        events[count].y = e->ie_Y;
        ++count;
        if (e->ie_Class == IECLASS_RAWKEY && e->ie_Code == (0x59 | IECODE_UP_PREFIX)) {
            over = TRUE;
        }
    }
    return list;
}

int main(int argc, char** argv)
{
    static struct Interrupt server;
    struct MsgPort* port = CreateMsgPort();
    struct IOStdReq* request = port ? (void*)CreateIORequest(port, sizeof(*request)) : NULL;
    FILE* out = argc > 1 ? fopen(argv[1], "w") : NULL;

    if (!out || !request || OpenDevice("input.device", 0, (struct IORequest*)request, 0)) {
        printf("EventLog FILE [SECONDS [SERIAL]]\n");
        return 20;
    }

    server.is_Node.ln_Name = "EventLog";
    server.is_Node.ln_Pri = 60; // before Intuition, which eats some
    server.is_Code = (void (*)())handler;
    request->io_Command = IND_ADDHANDLER;
    request->io_Data = &server;
    DoIO((struct IORequest*)request);

    // On exec's raw serial output, for a script that presses the keys. x86ume has none, and stops at this.
    for (const char* c = argc > 3 ? "EventLog is listening\n" : ""; *c; ++c) {
        register struct Library* a6 asm("a6") = (struct Library*)SysBase;
        register ULONG d0 asm("d0") = *c;
        __asm__ volatile("jsr a6@(-516)" : "+d"(d0) : "a"(a6) : "d1", "a0", "a1", "cc", "memory");
    }
    for (LONG ticks = 50 * (argc > 2 ? atoi(argv[2]) : 60); ticks > 0 && !over; ticks -= 10) {
        Delay(10);
    }

    request->io_Command = IND_REMHANDLER;
    request->io_Data = &server;
    DoIO((struct IORequest*)request);
    CloseDevice((struct IORequest*)request);

    for (ULONG i = 0; i < count; ++i) {
        fprintf(out, "%02x %02x %04x %d %d\n", events[i].class, events[i].code, events[i].qualifier, events[i].x,
            events[i].y);
    }
    fprintf(out, "end\n");
    fclose(out);
    return 0;
}

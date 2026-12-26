/* SPDX-License-Identifier: MPL-2.0 */
// InitModule FILE: starts a ROM module from the disk, for a test on a system whose ROM does not have it.
#include <exec/resident.h>
#include <stdio.h>

#include <proto/dos.h>
#include <proto/exec.h>

int main(int argc, char** argv)
{
    BPTR segments = argc > 1 ? LoadSeg(argv[1]) : 0;

    for (BPTR s = segments; s; s = *(BPTR*)BADDR(s)) {
        UWORD* at = (UWORD*)BADDR(s) + 2;
        UWORD* end = (UWORD*)((UBYTE*)BADDR(s) - 4 + ((ULONG*)BADDR(s))[-1]);

        for (; at + sizeof(struct Resident) / 2 <= end; ++at) {
            struct Resident* tag = (struct Resident*)at;

            if (tag->rt_MatchWord == RTC_MATCHWORD && tag->rt_MatchTag == tag) {
                APTR result = InitResident(tag, 0); // it stays loaded
                printf("%s: %s\n", tag->rt_Name, result ? "started" : "returned 0");
                return result ? 0 : 5;
            }
        }
    }
    printf("InitModule FILE: no module\n");
    return 20;
}

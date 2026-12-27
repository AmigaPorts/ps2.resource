# ps2.resource

A driver for a PC's PS/2 keyboard and mouse on AmigaOS 3.x, for 68k systems on PC hardware. It starts from the boot
ROM, before the boot menu, and gives what is typed and moved to `input.device`.

It works where `devicetree.resource` describes the controller:

- **m68k-machine**, with `ps2 = guest`: the interrupts are the Amiga's INT2 (`m68k,int2`).
- **Emu68 for PCs (x86ume)**: `interrupt.library` resolves the ones that the firmware names.
  It has to be version 1. Version 2 has other calls, and with it the driver does not start.

There are no addresses or interrupt numbers in the driver. A keyboard is a node whose `acpi,hid` or `acpi,cid` is
`PNP03xx`, and its first two `reg` entries are the data port and the status port. A mouse is one with `PNP0F03`, `0F0E`,
`0F12` or `0F13`; it has no ports of its own.

If there is no such node the driver does not start, and has no effect.

## Keys

By their place on the keyboard, as the keymap of the Amiga then has it.

| PC | Amiga |
|---|---|
| Windows, right Windows or Menu | left Amiga, right Amiga |
| F11 | Help |
| Num Lock, Scroll Lock | `(` and `)` on the keypad |
| Insert, Page Up, Page Down, Home, End, F12, Print Screen, Pause, media keys | the codes that `libraries/keymap.h` of AmigaOS 3.2 has for them |

Ctrl with both Amiga keys restarts the Amiga. Caps Lock has its light. Before AmigaOS 3.2 the keyboard repeats keys
by itself, and not at the rate set in Input preferences.

## Mouse

- Left, right and middle: `IECLASS_RAWMOUSE`, as an Amiga mouse.
- Wheel, and the fourth button: the NewMouse standard. Raw key codes `0x7A` (up), `0x7B` (down) and `0x7E` (fourth
  button), each as `IECLASS_RAWKEY` and as class `0x16`. AmigaOS 3.2 scrolls with them; older systems need a program such
  as FreeWheel.
- The fifth button has no code in that standard, and is ignored.

A mouse with a wheel is found with the IntelliMouse and Explorer sequences. One that is plugged in after the start is
not found: PS/2 was not made for that.

## Limits

- Tested in QEMU only: on m68k-machine and x86ume, with the q35 machine.
- On a PC whose firmware pretends that a USB keyboard is a PS/2 one, that ends when a USB driver takes the USB
  controller.
- The PC's other commands on the controller, such as the one that resets the PC, are not used.

## Building

As the other AmigaPorts drivers, with CMake in the `amigadev/crosstools:m68k-amigaos` image:

    cmake -B build -DM68K_CPU=custom -DM68K_FPU=custom -DM68K_CRT=custom
    cmake --build build

`-DPS2_DEBUG=ON` has it say with `RawPutChar()` what it finds. Not on x86ume, where that waits for ever.

The driver was written with the help of an AI assistant (Claude).

## Licence

MPL-2.0. The build files and the linker script are from
[virtioblk.device](https://github.com/AmigaPorts/virtioblk.device), and through it from
[sata.device](https://github.com/AmigaPorts/sata.device).

# cascade-refreshed

Cascade emulator, fixed to build properly on a modern Linux setup

## Building

Tested on Ubuntu 24.04 with Qt 5.15.

Install the dependencies (Debian/Ubuntu):

```bash
sudo apt install build-essential qtbase5-dev qtbase5-dev-tools libftdi-dev libusb-1.0-0-dev zlib1g-dev
```

Build:

```bash
make
```

This produces the emulator at `pc/hiscanemu` and the serial/FTDI dump tools in `scripts/`.

To use a qmake other than the one on your `PATH`, pass it explicitly:

```bash
make QMAKE_PC=/usr/lib/x86_64-linux-gnu/qt5/bin/qmake
```

To build without FTDI support (drops the `libftdi` dependency):

```bash
make QMAKE_RULES=noftdi
```

To rebuild from scratch, run `make clean` and delete `pc/Makefile`.

The `wm8650` and `win32` cross-compile targets are still in the Makefile but are not built by default and have not been tested.

## Running

```bash
./pc/hiscanemu [-i <interface>] [-s <driver-or-tty>] roms/<rom>.DAT
```

Without `-i`, the emulator uses the `fake` interface (simulated vehicle). To talk to a real ECU, pick one:

| `-i`   | Interface                                                                 |
|--------|---------------------------------------------------------------------------|
| `kcan` | K-line + CAN through an FTDI serial cable (what the Windows release used)  |
| `kl`   | K-line only through an FTDI serial cable                                  |
| `ftdi` | K-line through an FT232 (0403:6001) via libftdi, bit-bang mode             |
| `elm`  | ELM327 adapter; `-s` is the tty path, e.g. `-s /dev/ttyUSB0`              |
| `fake` | Simulated vehicle (default)                                               |

For `kcan` and `kl`, `-s` is the name of a **kernel USB-serial driver**, not a tty path: the emulator waits for a `ttyUSB*` port bound to that driver and picks it up when the cable is plugged in. It defaults to `ftdi_sio`, so with an FTDI cable this is all you need:

```bash
./pc/hiscanemu -i kcan roms/<rom>.DAT
```

The **Interface** box shows the port that was found (e.g. `/dev/ttyUSB0`), or `none` while it is still waiting.

`-i ftdi` detaches the cable from `ftdi_sio` and does not reattach it on exit, so `/dev/ttyUSB0` disappears until you replug the cable. Using it needs access to the raw USB device (on Debian/Ubuntu, membership in `plugdev`).

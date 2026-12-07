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
./pc/hiscanemu roms/<rom>.DAT
```

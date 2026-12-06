# PSL1GHT API validation notes

This document records APIs checked against the upstream `ps3dev/PSL1GHT` sample sources. It is not a substitute for compiling with the exact toolchain used by the project.

## Confirmed sample patterns

- The upstream `samples/input/padtest` sample includes `<io/pad.h>` and uses `PadInfo`, `PadData`, `ioPadInit(7)`, `ioPadGetInfo`, `ioPadGetData`, and `ioPadEnd`.
- The upstream `samples/input/camera` sample includes `<sysutil/events.h>` and uses `sysRegisterCallback`, `sysCheckCallback`, and `sysUnregisterCallback` to handle the XMB exit request.
- Current upstream sample Makefiles include `$(PSL1GHT)/host/ppu.mk`, define `TARGET`, `SOURCE`, `INCLUDE`, `LIBS`, `TITLE`, `APPID`, and `CONTENTID`, then build with `make` and `make pkg`.

## Current code scope

`source/controller.c` implements the verified controller polling pattern. `source/main.c` registers the system callback and keeps the main loop responsive to callbacks.

## Not yet implemented

- RSX renderer and XMB-inspired layout.
- Font rendering. We will select a supported renderer after validating its API and build dependencies; we will not enlarge bitmap fonts.
- Audio, networking, AI bridge, system power commands, and resident XMB integration.

## Upstream references

- PSL1GHT README: https://github.com/ps3dev/PSL1GHT
- Controller sample: https://github.com/ps3dev/PSL1GHT/tree/master/samples/input/padtest
- XMB exit callback example: https://github.com/ps3dev/PSL1GHT/tree/master/samples/input/camera
- Current sample Makefile: https://github.com/ps3dev/PSL1GHT/blob/master/samples/input/camera/Makefile

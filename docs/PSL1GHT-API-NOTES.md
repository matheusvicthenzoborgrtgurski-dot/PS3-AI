# PSL1GHT API validation notes

The current source was checked against the upstream `ps3dev/PSL1GHT` public headers and samples. These notes intentionally describe the current header names, not older aliases that appear in some historical sample code.

## Controller input

The current upstream header `ppu/include/io/pad.h` defines the types `padInfo` and `padData`, plus the button fields used by this project: `BTN_UP`, `BTN_DOWN`, `BTN_LEFT`, `BTN_RIGHT`, `BTN_CROSS`, `BTN_CIRCLE`, `BTN_START`, `BTN_SELECT`, `BTN_L1`, and `BTN_R1`.

The controller module uses `ioPadInit`, `ioPadGetInfo`, `ioPadGetData`, and `ioPadEnd` from that header.

## System events and XMB exit

The current upstream header `ppu/include/sysutil/sysutil.h` defines `sysUtilRegisterCallback`, `sysUtilCheckCallback`, and `sysUtilUnregisterCallback`, along with `SYSUTIL_EVENT_SLOT0` and `SYSUTIL_EXIT_GAME`.

The main loop checks system callbacks continuously and exits its loop when the system sends `SYSUTIL_EXIT_GAME`, then unregisters the callback and releases controller input.

## Build conventions

Current upstream sample Makefiles include `$(PSL1GHT)/host/ppu.mk`, define `TARGET`, `SOURCE`, `INCLUDE`, `LIBS`, `TITLE`, `APPID`, and `CONTENTID`, then use `make` / `make pkg`.

## Upstream references

- PSL1GHT repository: https://github.com/ps3dev/PSL1GHT
- Controller header: https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/io/pad.h
- System utility header: https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sysutil/sysutil.h
- Controller sample: https://github.com/ps3dev/PSL1GHT/tree/master/samples/input/padtest
- Current sample Makefile: https://github.com/ps3dev/PSL1GHT/blob/master/samples/input/camera/Makefile

# Build status

## Current stage: source scaffold

The repository now contains the initial native application structure and a DualShock 3 input module based on upstream PSL1GHT examples.

This scaffold has not yet been compiled or tested on a PS3. Do not treat it as an installable PKG. The next step is to add the renderer and validate the complete build in GitHub Actions before asking for console testing.

## Build environment requirements

- PS3DEV toolchain for PPU.
- PSL1GHT headers, libraries, and host build rules.
- Environment variable `PSL1GHT` pointing to the installed SDK.
- `make` and the PS3 package tools supplied by the selected SDK distribution.

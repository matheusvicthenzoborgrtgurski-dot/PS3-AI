# RSX chat renderer

The Alpha chat screen now uses a native PSL1GHT RSX display path:

- Reads the active video resolution and configures XRGB output.
- Allocates two RSX display buffers and alternates them with vertical-sync flips.
- Rasterizes the retro chat UI into the back buffer; the displayed buffer is not rebuilt while idle.
- Keeps the composer area fixed at the bottom and shows the latest seven conversation entries.
- Uses a small built-in 5x7 bitmap alphabet for the initial renderer; this is intentionally a temporary font until the FreeType asset pipeline is integrated.
- Mouse pointer position is retained as state. Pointer movement restores and redraws only its small saved rectangle in each buffer, rather than rebuilding the conversation.

## Current interaction

- DualShock 3: up/down scroll, Select clears local history, Circle exits.
- Mouse: pointer movement is rendered independently; click actions and text entry are not wired yet.
- USB keyboard / OSK text entry is still a separate next step.
- The AI API is intentionally not connected in this stage.

The framebuffer setup and flip sequence follow the PSL1GHT samples/graphics/videoTest and samples/graphics/cairo examples. This is an initial renderer implementation and still needs a successful CI build plus console validation before being treated as hardware-tested.

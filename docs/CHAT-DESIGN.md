# PS3-AI — chat-only interface plan

The first usable interface is a single conversation screen. The old multi-section menu is not part of the target UI.

## Conversation behavior

- Keep the message composer fixed at the bottom.
- Keep a bounded history of 32 messages in a ring buffer; new messages replace the oldest only after the limit is reached.
- Show up to seven message rows at once. New messages return the view to the bottom; D-pad scrolling can inspect older messages.
- Keep user, assistant and system messages separately identified.
- Limit each stored message to 383 UTF-8 bytes and the composer to 255 UTF-8 bytes.

## Input

- DualShock 3 remains available for navigation and confirmation.
- PSL1GHT exposes a documented USB mouse interface in `io/mouse.h`; mouse polling reports relative movement and button state.
- The cursor position is state, not a newly allocated image. The future renderer must redraw only the cursor layer/region when the mouse moves, and must not rebuild the chat history or recreate cursor assets every frame.
- The current PSL1GHT tree includes the system on-screen keyboard (OSK) sample. It does not expose a matching public USB keyboard header alongside `io/mouse.h`. Physical USB keyboard support must therefore be verified separately before being advertised as complete. The OSK is the safe initial text-entry fallback.

## Rendering and API status

The chat data model and mouse input polling are separate from rendering. The current application still uses diagnostic console output; a visible RSX chat renderer and OSK lifecycle are subsequent implementation work. No network/API request is made in this stage.

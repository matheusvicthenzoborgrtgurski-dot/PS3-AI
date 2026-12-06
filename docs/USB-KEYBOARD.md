# USB keyboard input

- Uses PSL1GHT's public `io/kb.h` API.
- Initializes one USB keyboard slot and configures character-input / ASCII mode.
- Printable ASCII characters are appended to the chat composer.
- Backspace edits the composer; Enter submits the current message.
- The keyboard is polled in the existing main loop; no separate busy-wait loop is introduced.
- The PS3 on-screen keyboard is not used in this step. A connected USB keyboard is the direct input path.
- Character input currently handles ASCII; full UTF-8 composition and keyboard-layout edge cases remain future work.


## Mouse

- The pointer is updated independently from the chat redraw.
- A left click in the lower composer area submits the text currently entered with the USB keyboard.
- Mouse movement alone never triggers a full chat redraw.

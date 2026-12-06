# PS3-AI OpenRouter Bridge

A small Python HTTP bridge for the PS3 client. It uses only the Python standard
library; no third-party packages are required.

## Configuration

Set these environment variables on the computer/phone that will run the bridge:

- `OPENROUTER_API_KEY`: your OpenRouter key (keep it private).
- `OPENROUTER_MODEL`: optional; defaults to `openrouter/free`.
- `PS3AI_BRIDGE_TOKEN`: strongly recommended shared token for requests from the PS3.
- `PS3AI_BRIDGE_HOST`: optional; defaults to `0.0.0.0`.
- `PS3AI_BRIDGE_PORT`: optional; defaults to `8765`.

Do not commit a real key or token. Do not send either value in chat.

## Start

Run from this directory:

```sh
python3 server.py
```

Find the local IPv4 address of the device running the bridge. The PS3 and bridge
must be on the same trusted home network. The PS3 will later call:

- `GET http://BRIDGE_IP:8765/health`
- `POST http://BRIDGE_IP:8765/chat`

For chat, send JSON with a `messages` array containing only `user` and
`assistant` entries, oldest first. The latest entry must be a user message.
When `PS3AI_BRIDGE_TOKEN` is set, include it in the `X-PS3AI-Token` header.

Example request body:

```json
{
  "messages": [
    {"role": "user", "content": "Oi!"},
    {"role": "assistant", "content": "Ola! Como posso ajudar?"},
    {"role": "user", "content": "O que voce consegue fazer?"}
  ]
}
```

Success response: `{"ok":true,"reply":"...","model":"..."}`.
Errors return `{"ok":false,"error":"..."}`.

## Free model limits

The default `openrouter/free` router selects an available free model. Free
models are rate-limited and availability can change. The PS3 client should show
a friendly message when the bridge reports a rate limit or provider error.

## Network safety

This bridge is intended for a trusted local network, not direct public exposure.
Use a non-empty `PS3AI_BRIDGE_TOKEN`. Do not forward port 8765 from your router.
The API key remains on the bridge device and is never sent to the PS3.

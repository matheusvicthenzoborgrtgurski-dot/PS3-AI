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


## Current date and live web search

The bridge adds the phone's current local date/time to every AI request. This
helps answer date questions correctly without relying on the model's training cutoff.

Live web search is enabled by default and uses DuckDuckGo HTML results through
the phone's internet connection. Requests that clearly ask for current information
or web research trigger a search. The retrieved titles, short snippets and URLs
are passed to the model, which is instructed to cite useful source links and
avoid inventing information.

Optional setting:

- `PS3AI_WEB_SEARCH=0`: disable web search. The default is enabled.

Search is best-effort: search engines may block or limit requests, pages may move,
and snippets are not a substitute for opening and checking the original source.
No new API key is required for this search feature. The OpenRouter key remains
private on the phone, and the PS3 PKG does not need to be rebuilt for bridge-only
updates.


## GitHub repository search and Gemini second opinion

When a request triggers live research, the bridge also searches public GitHub
repositories through the GitHub REST API. It does not require a GitHub token.
Unauthenticated GitHub search has a low request limit, so the bridge keeps each
search small. Repository results are references only; the AI must not assume
that a repository is safe, maintained, or working without checking it.

Gemini is an optional second AI opinion. To enable it, create a Gemini API key
in Google AI Studio and set these environment variables on the phone:

- `GEMINI_API_KEY`: private Gemini API key (never commit or share it).
- `GEMINI_MODEL`: optional; defaults to `gemini-3.5-flash-lite`.

The bridge sends the user's latest question and the available research snippets
to Gemini, then gives its response to the main model as a second opinion.
Gemini is not automatically doing a Google Search in this configuration.
Google's free tier has model and usage limits that can change. If no Gemini key
is configured or Gemini is temporarily unavailable, the main AI continues
without the second opinion. No PS3 PKG rebuild is needed for these bridge changes.


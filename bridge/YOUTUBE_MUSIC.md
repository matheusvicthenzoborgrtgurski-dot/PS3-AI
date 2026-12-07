# YouTube Music library integration

The PS3-AI bridge serves the metadata imported from the DeepPlay plugin archive.

## Imported data

- 57 music-track records
- 7 playlist records
- 64 total entries

The source file is `music_library.tsv`. Each line contains a video/playlist ID, title, artist or playlist description, duration in seconds, and an optional item kind (`P` for playlist; tracks default to `M`).

## Bridge endpoint

- `GET /music/library`
- Requires the same `X-PS3AI-Token` header as the chat and plugin endpoints.
- Returns UTF-8 tab-separated metadata only.

## PS3 interface

Open the plugin manager with START, select YouTube Music, and confirm with X. The app fetches the imported library from the phone bridge and displays tracks and playlists. D-pad up/down changes selection; Circle returns.

## Important limitations

This integration does not load or execute DeepPlay's `module.sprx`. The SPRX depends on the DeepWater host API, which PS3-AI does not implement. This first native integration browses the imported metadata only. It does not authenticate to Google, perform live YouTube Music searches, resolve stream URLs, or play audio. Those require separate compatible services and a PS3 audio pipeline.

#!/usr/bin/env python3
"""Small LAN bridge between PS3-AI and OpenRouter. Python standard library only."""
import json
import os
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

HOST = os.environ.get("PS3AI_BRIDGE_HOST", "0.0.0.0")
PORT = int(os.environ.get("PS3AI_BRIDGE_PORT", "8765"))
MODEL = os.environ.get("OPENROUTER_MODEL", "openrouter/free")
API_URL = "https://openrouter.ai/api/v1/chat/completions"
MAX_BODY = 32768
MAX_MESSAGES = 20
MAX_CONTENT = 4000
SYSTEM_PROMPT = os.environ.get(
    "PS3AI_SYSTEM_PROMPT",
    "Voce e o PS3-AI, um assistente prestativo. Responda em portugues "
    "quando o usuario escrever em portugues. Seja claro e objetivo."
)


def send_json(handler, status, payload):
    raw = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(raw)))
    handler.send_header("Cache-Control", "no-store")
    handler.end_headers()
    handler.wfile.write(raw)


class BridgeHandler(BaseHTTPRequestHandler):
    server_version = "PS3AI-Bridge/0.1"

    def log_message(self, fmt, *args):
        # Avoid logging request bodies, messages, or credentials.
        sys.stderr.write("[PS3AI] " + (fmt % args) + "\n")

    def do_HEAD(self):
        # Older browsers (including the PS3 browser) may probe a URL with HEAD.
        # Return the same health headers as GET, but correctly omit the body.
        if self.path != "/health":
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            return
        raw = json.dumps({
            "ok": True, "provider": "openrouter", "model": MODEL
        }, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()

    def do_GET(self):
        if self.path != "/health":
            send_json(self, 404, {"ok": False, "error": "not_found"})
            return
        send_json(self, 200, {"ok": True, "provider": "openrouter", "model": MODEL})

    def do_POST(self):
        if self.path != "/chat":
            send_json(self, 404, {"ok": False, "error": "not_found"})
            return

        expected_token = os.environ.get("PS3AI_BRIDGE_TOKEN", "")
        if expected_token and self.headers.get("X-PS3AI-Token", "") != expected_token:
            send_json(self, 401, {"ok": False, "error": "unauthorized"})
            return

        api_key = os.environ.get("OPENROUTER_API_KEY", "").strip()
        if not api_key:
            send_json(self, 503, {"ok": False, "error": "bridge_not_configured"})
            return

        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            length = 0
        if length <= 0 or length > MAX_BODY:
            send_json(self, 413, {"ok": False, "error": "invalid_body_size"})
            return

        try:
            body = json.loads(self.rfile.read(length).decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            send_json(self, 400, {"ok": False, "error": "invalid_json"})
            return

        messages = body.get("messages") if isinstance(body, dict) else None
        if not isinstance(messages, list) or not messages or len(messages) > MAX_MESSAGES:
            send_json(self, 400, {"ok": False, "error": "invalid_messages"})
            return

        safe_messages = [{"role": "system", "content": SYSTEM_PROMPT}]
        for item in messages:
            if not isinstance(item, dict):
                send_json(self, 400, {"ok": False, "error": "invalid_message"})
                return
            role = item.get("role")
            content = item.get("content")
            if role not in ("user", "assistant") or not isinstance(content, str):
                send_json(self, 400, {"ok": False, "error": "invalid_message"})
                return
            content = content.strip()
            if not content or len(content) > MAX_CONTENT:
                send_json(self, 400, {"ok": False, "error": "invalid_message_length"})
                return
            safe_messages.append({"role": role, "content": content})

        if safe_messages[-1]["role"] != "user":
            send_json(self, 400, {"ok": False, "error": "last_message_must_be_user"})
            return

        payload = json.dumps({
            "model": MODEL,
            "messages": safe_messages,
            "max_tokens": 512,
            "temperature": 0.7,
            "stream": False
        }).encode("utf-8")
        request = Request(
            API_URL,
            data=payload,
            headers={
                "Authorization": "Bearer " + api_key,
                "Content-Type": "application/json",
                "X-OpenRouter-Title": "PS3-AI"
            },
            method="POST"
        )

        try:
            with urlopen(request, timeout=45) as response:
                result = json.loads(response.read().decode("utf-8"))
            choices = result.get("choices") or []
            if not choices:
                send_json(self, 502, {"ok": False, "error": "empty_ai_response"})
                return
            message = choices[0].get("message") or {}
            reply = message.get("content", "")
            if isinstance(reply, list):
                reply = "".join(
                    part.get("text", "") for part in reply if isinstance(part, dict)
                )
            if not isinstance(reply, str) or not reply.strip():
                send_json(self, 502, {"ok": False, "error": "empty_ai_response"})
                return
            send_json(self, 200, {
                "ok": True,
                "reply": reply.strip(),
                "model": result.get("model", MODEL)
            })
        except HTTPError as exc:
            # Do not forward provider response bodies, which may contain sensitive data.
            status = 429 if exc.code == 429 else 502
            send_json(self, status, {
                "ok": False,
                "error": "openrouter_rate_limit" if exc.code == 429 else "openrouter_request_failed",
                "provider_status": exc.code
            })
        except (URLError, TimeoutError):
            send_json(self, 502, {"ok": False, "error": "openrouter_unreachable"})
        except (ValueError, KeyError, TypeError):
            send_json(self, 502, {"ok": False, "error": "invalid_provider_response"})


if __name__ == "__main__":
    print("PS3-AI bridge listening on %s:%d (model: %s)" % (HOST, PORT, MODEL))
    print("Set OPENROUTER_API_KEY in the environment; never put it in the PS3 PKG.")
    if not os.environ.get("PS3AI_BRIDGE_TOKEN"):
        print("WARNING: PS3AI_BRIDGE_TOKEN is empty; set one to restrict LAN access.")
    HTTPServer((HOST, PORT), BridgeHandler).serve_forever()

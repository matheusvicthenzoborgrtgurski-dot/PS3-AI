"""Safe, local plugin registry for the PS3-AI bridge.

Only built-in Python integrations are toggleable. External binary modules are
listed for visibility but are never loaded or executed by this manager.
"""
import json
import os
import threading

BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STATE_FILE = os.path.join(BASE_DIR, "plugins.json")
_LOCK = threading.Lock()

_BUILTINS = [
    {"id": "web_search", "name": "Pesquisa na Web",
     "description": "Pesquisa DuckDuckGo, Bing e Google News.",
     "kind": "bridge", "enabled": True, "available": True},
    {"id": "github", "name": "Pesquisa GitHub",
     "description": "Pesquisa repositórios públicos do GitHub.",
     "kind": "bridge", "enabled": True, "available": True},
    {"id": "brewology", "name": "Catálogo Brewology",
     "description": "Consulta lançamentos e páginas de homebrew para PS3.",
     "kind": "bridge", "enabled": True, "available": True},
    {"id": "youtube_music", "name": "YouTube Music",
     "description": "Plugin externo do DeepPlay/DeepWater; não é um plugin Python da PS3-AI.",
     "kind": "external", "enabled": False, "available": False,
     "status": "incompatible", "requires": "DeepWater 00.61+"}
]


def _read_state():
    try:
        with open(STATE_FILE, "r", encoding="utf-8") as stream:
            data = json.load(stream)
        if isinstance(data, dict):
            return data
    except (OSError, ValueError, TypeError):
        pass
    return {}


def _write_state(state):
    temp = STATE_FILE + ".tmp"
    with open(temp, "w", encoding="utf-8") as stream:
        json.dump(state, stream, ensure_ascii=False, indent=2)
    os.replace(temp, STATE_FILE)


def list_plugins():
    with _LOCK:
        saved = _read_state()
        result = []
        for item in _BUILTINS:
            plugin = dict(item)
            if plugin["kind"] == "bridge":
                plugin["enabled"] = bool(saved.get(plugin["id"], plugin["enabled"]))
                plugin["status"] = "active" if plugin["enabled"] else "disabled"
            result.append(plugin)
        return result


def plugin_enabled(plugin_id):
    return any(p["id"] == plugin_id and p["enabled"] for p in list_plugins())


def set_plugin_enabled(plugin_id, enabled):
    if not isinstance(plugin_id, str) or not isinstance(enabled, bool):
        return False, "invalid_arguments"
    with _LOCK:
        target = next((p for p in _BUILTINS if p["id"] == plugin_id), None)
        if target is None:
            return False, "plugin_not_found"
        if target["kind"] != "bridge":
            return False, "external_plugin_not_managed"
        saved = _read_state()
        saved[plugin_id] = enabled
        _write_state(saved)
        return True, "updated"

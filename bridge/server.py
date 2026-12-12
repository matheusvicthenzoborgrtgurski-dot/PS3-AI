#!/usr/bin/env python3
"""LAN bridge between PS3-AI, OpenRouter and optional live web search."""
import json
import os
import html
import ipaddress
import xml.etree.ElementTree as ET
import re
import sys
import time
import unicodedata
from datetime import datetime
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.error import HTTPError, URLError
from urllib.parse import parse_qs, urlencode, urlparse
from urllib.request import Request, urlopen

from plugins.manager import list_plugins, plugin_enabled, set_plugin_enabled

HOST = os.environ.get("PS3AI_BRIDGE_HOST", "0.0.0.0")
PORT = int(os.environ.get("PS3AI_BRIDGE_PORT", "8765"))
MODEL = os.environ.get("OPENROUTER_MODEL", "openrouter/free")
API_URL = "https://openrouter.ai/api/v1/chat/completions"
SEARCH_URL = "https://html.duckduckgo.com/html/"
BING_RSS_URL = "https://www.bing.com/search?format=rss&"
GOOGLE_NEWS_RSS_URL = "https://news.google.com/rss/search?"
WEB_SEARCH_ENABLED = os.environ.get("PS3AI_WEB_SEARCH", "1").strip() != "0"
MAX_BODY = 32768
MAX_MESSAGES = 20
MAX_CONTENT = 4000
MAX_SEARCH_RESULTS = 5
SYSTEM_PROMPT = os.environ.get(
    "PS3AI_SYSTEM_PROMPT",
    "Voce e o PS3-AI, um assistente prestativo. Responda em portugues "
    "quando o usuario escrever em portugues. Seja claro e objetivo. "
    "Use a data e hora fornecidas no contexto como referencia atual. "
    "Quando houver resultados de pesquisa, baseie neles as afirmacoes atuais, "
    "cite os links pelo titulo e URL e deixe claro quando nao houver evidencia suficiente. "
    "Nunca invente fontes, datas ou fatos."
)

SEARCH_HINTS = (
    "pesquise", "pesquisa", "pesquisar", "procure na internet", "busque na internet",
    "na internet", "fontes atuais", "informacoes atuais", "informações atuais",
    "noticias", "notícias", "ultimas", "últimas", "mais recente", "atualizado",
    "atualizada", "hoje", "agora", "cotacao", "cotação", "preco atual", "preço atual",
    "quanto custa", "previsao do tempo", "previsão do tempo", "resultado de hoje",
    "lancamento", "lançamento", "versao atual", "versão atual", "quem e o presidente",
    "quem é o presidente", "placar", "eleicoes", "eleições",
    "atualmente", "atual", "recentemente", "ultimos meses", "últimos meses",
    "final do ano", "fim do ano", "neste ano", "este ano", "neste final",
    "no momento", "em 2026", "em 2025",
    "homebrew", "homebrews", "ps3 hen", "ps3 cfw", "webman", "multiman",
    "github", "repositorio", "repositório", "codigo fonte", "código fonte",
    "irisman", "brewology", "firmware do ps3", "desbloqueio do ps3"
)


KNOWLEDGE_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "knowledge.json")
KNOWLEDGE_MAX_ITEMS = 300

# DHCP-safe discovery: the authenticated PS3 connection registers its source IP.
PS3_CLIENT_IP = None
WEBMAN_TIMEOUT = 4
PENDING_PS3_COMMANDS = {}
PS3_COMMAND_CONFIRM_TIMEOUT = 90


class BrewologyParser(HTMLParser):
    """Collect PS3 release links from Brewology's public new-releases page."""
    def __init__(self):
        HTMLParser.__init__(self)
        self.items = []
        self.current = None

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == "a":
            href = attrs.get("href", "")
            if href.startswith("/"):
                href = "https://store.brewology.com" + href
            path = urlparse(href).path
            # Ignore navigation links; release detail pages use /ps3/<slug>/.
            slug = path.strip("/").split("/")[-1].lower()
            navigation_slugs = {
                "new", "apps", "games", "dev", "emulators",
                "multiman-themes", "multiman-plugins", "guides"
            }
            if (href.startswith("https://store.brewology.com/")
                    and path.startswith("/ps3/")
                    and len(path.strip("/").split("/")) >= 2
                    and slug not in navigation_slugs):
                self.current = {"title": "", "url": href, "snippet": ""}
                self.items.append(self.current)

    def handle_data(self, data):
        if self.current is not None:
            value = re.sub(r"\s+", " ", data).strip()
            if value:
                self.current["title"] = (self.current["title"] + " " + value).strip()

    def handle_endtag(self, tag):
        if tag == "a":
            self.current = None


def search_brewology():
    """Read Brewology's public PS3 release list; never download or execute files."""
    request = Request(
        "https://store.brewology.com/ps3/new/",
        headers={"User-Agent": "Mozilla/5.0 (compatible; PS3AI/1.0)"}
    )
    with urlopen(request, timeout=12) as response:
        page = response.read(350000).decode("utf-8", "replace")
    parser = BrewologyParser()
    parser.feed(page)
    results = []
    seen = set()
    for item in parser.items:
        title = _clean_text(item.get("title", ""))
        url = item.get("url", "")
        if not title or url in seen:
            continue
        seen.add(url)
        results.append({
            "title": title[:180],
            "url": url[:700],
            "snippet": "Listagem pública de lançamentos e atualizações de homebrew para PS3 no Brewology.",
            "engine": "Brewology"
        })
        if len(results) >= MAX_SEARCH_RESULTS:
            break
    return results


def _knowledge_read():
    try:
        with open(KNOWLEDGE_FILE, "r", encoding="utf-8") as handle:
            data = json.load(handle)
        return data if isinstance(data, list) else []
    except (OSError, ValueError, TypeError):
        return []


def update_knowledge(items):
    """Persist source metadata only; never store or execute downloaded code."""
    if not items:
        return 0
    data = _knowledge_read()
    now = datetime.now().astimezone().isoformat(timespec="seconds")
    by_url = {item.get("url"): item for item in data if isinstance(item, dict)}
    added = 0
    for item in items:
        url = item.get("url", "")
        if not url.startswith(("https://", "http://")):
            continue
        record = {
            "title": _clean_text(item.get("title", ""))[:180],
            "url": url[:700],
            "snippet": _clean_text(item.get("snippet", ""))[:500],
            "source": item.get("engine", "Web")[:40],
            "seen_at": now
        }
        if url not in by_url:
            added += 1
        by_url[url] = record
    saved = list(by_url.values())[-KNOWLEDGE_MAX_ITEMS:]
    temp_path = KNOWLEDGE_FILE + ".tmp"
    try:
        with open(temp_path, "w", encoding="utf-8") as handle:
            json.dump(saved, handle, ensure_ascii=False, indent=2)
        os.replace(temp_path, KNOWLEDGE_FILE)
    except OSError:
        return 0
    return added


def search_knowledge(question, limit=4):
    """Retrieve previously seen sources by overlapping meaningful query words."""
    words = set(re.findall(r"[a-z0-9]{3,}", question.lower()))
    ignored = {"pesquise", "pesquisa", "sobre", "para", "com", "uma", "que", "como",
               "the", "and", "for", "from", "what", "latest", "recent"}
    words -= ignored
    if not words:
        return []
    ranked = []
    for item in _knowledge_read():
        if not isinstance(item, dict):
            continue
        text = " ".join((item.get("title", ""), item.get("snippet", ""), item.get("url", ""))).lower()
        score = sum(1 for word in words if word in text)
        if score:
            ranked.append((score, item))
    ranked.sort(key=lambda pair: pair[0], reverse=True)
    return [item for _, item in ranked[:limit]]


class SearchParser(HTMLParser):
    """Extract DuckDuckGo HTML result titles, links and snippets."""
    def __init__(self):
        HTMLParser.__init__(self)
        self.items = []
        self.target = None
        self.field = None
        self.end_tag = None

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        classes = attrs.get("class", "")
        if tag == "a" and "result__a" in classes:
            href = attrs.get("href", "")
            parsed = urlparse(href)
            if parsed.netloc.endswith("duckduckgo.com"):
                href = parse_qs(parsed.query).get("uddg", [href])[0]
            item = {"title": "", "url": href, "snippet": ""}
            self.items.append(item)
            self.target = item
            self.field = "title"
            self.end_tag = "a"
        elif "result__snippet" in classes and self.items:
            self.target = self.items[-1]
            self.field = "snippet"
            self.end_tag = tag

    def handle_data(self, data):
        if self.target is not None and self.field:
            self.target[self.field] += data

    def handle_endtag(self, tag):
        if self.end_tag == tag:
            self.target = None
            self.field = None
            self.end_tag = None

def wants_web_search(question):
    text = question.lower()
    return any(term in text for term in SEARCH_HINTS)


def _clean_text(value):
    value = re.sub(r"<[^>]+>", " ", value or "")
    return re.sub(r"\s+", " ", html.unescape(value)).strip()


def _rss_search(url, params, engine):
    request = Request(
        url + urlencode(params),
        headers={"User-Agent": "Mozilla/5.0 (compatible; PS3AI/1.0)"}
    )
    with urlopen(request, timeout=10) as response:
        raw = response.read(120000)
    root = ET.fromstring(raw)
    results = []
    for item in root.findall(".//item"):
        title = _clean_text(item.findtext("title", ""))
        link = (item.findtext("link", "") or "").strip()
        snippet = _clean_text(item.findtext("description", ""))
        if title and link.startswith(("http://", "https://")):
            results.append({
                "title": title[:180], "url": link[:700],
                "snippet": snippet[:500], "engine": engine
            })
        if len(results) >= MAX_SEARCH_RESULTS:
            break
    return results


def _is_relevant_result(item, question):
    """Require concrete PS3 homebrew terms, not generic PlayStation mentions."""
    title = item.get("title", "").lower()
    url = item.get("url", "").lower()
    snippet = item.get("snippet", "").lower()
    text = " ".join((title, url, snippet))
    q = question.lower()
    ps3_topic = any(term in q for term in (
        "ps3", "playstation", "homebrew", "hen", "cfw", "webman", "multiman"
    ))
    if not ps3_topic:
        return True

    # These are specific homebrew names, exploit/community sites, or terms.
    strong_terms = (
        "homebrew", "ps3 hen", "hen 4.", "custom firmware", " ps3 cfw",
        "webman mod", "webman", "multiman", "multi man", "irisman",
        "brewology", "psx-place", "ps3xploit", "evilnat", "ferrox",
        "rebug", "pkg installer", "homebrew enabler", "plugin manager",
        "ps3 homebrew"
    )
    return any(term in text for term in strong_terms)

def _keep_relevant(results, question):
    kept = []
    seen = set()
    for item in results:
        if not _is_relevant_result(item, question):
            continue
        url = item.get("url", "")
        if url in seen:
            continue
        seen.add(url)
        kept.append(item)
        if len(kept) >= MAX_SEARCH_RESULTS:
            break
    return kept


def search_web(question):
    """Free public search fallback chain with basic topic relevance checks."""
    if not WEB_SEARCH_ENABLED:
        return []
    query = question.strip()[:300]
    errors = []

    # 1) Direct source: Brewology's PS3 release catalogue.
    ps3_topic = any(term in question.lower() for term in (
        "ps3", "playstation", "homebrew", "hen", "cfw", "webman", "multiman"
    ))
    if ps3_topic and plugin_enabled("brewology"):
        try:
            direct = search_brewology()
            direct = _keep_relevant(direct, question)
            if direct:
                return direct
        except (HTTPError, URLError, TimeoutError, ValueError):
            pass

    # 2) DuckDuckGo HTML
    try:
        request = Request(
            SEARCH_URL + "?" + urlencode({"q": query, "kl": "br-pt"}),
            headers={"User-Agent": "Mozilla/5.0 (compatible; PS3AI/1.0)"}
        )
        with urlopen(request, timeout=10) as response:
            page = response.read(120000).decode("utf-8", "replace")
        parser = SearchParser()
        parser.feed(page)
        results = []
        for item in parser.items:
            url = item.get("url", "").strip()
            title = re.sub(r"\s+", " ", item.get("title", "")).strip()
            snippet = re.sub(r"\s+", " ", item.get("snippet", "")).strip()
            if not url.startswith(("http://", "https://")) or not title:
                continue
            results.append({
                "title": title[:180], "url": url[:700],
                "snippet": snippet[:500], "engine": "DuckDuckGo"
            })
        results = _keep_relevant(results, question)
        if results:
            return results
    except (HTTPError, URLError, TimeoutError, ValueError) as exc:
        errors.append("DuckDuckGo: " + str(exc))

    # Search technical PS3 topics in English as well: many release pages are
    # indexed under English terminology even when the user asks in Portuguese.
    ps3_topic = any(term in question.lower() for term in (
        "ps3", "playstation", "homebrew", "hen", "cfw", "webman", "multiman"
    ))
    if ps3_topic:
        year_match = re.search(r"\b20\d{2}\b", question)
        year = year_match.group(0) if year_match else str(datetime.now().year)
        search_query = '"PS3 homebrew" OR "PS3 HEN" OR "PS3 CFW" OR WebMAN OR multiMAN OR IrisMAN ' + year
    else:
        search_query = query

    # 3) Bing RSS, accepting only hits related to the requested subject.
    try:
        results = _rss_search(BING_RSS_URL, {"q": search_query}, "Bing RSS")
        results = _keep_relevant(results, question)
        if results:
            return results
    except (HTTPError, URLError, TimeoutError, ValueError, ET.ParseError) as exc:
        errors.append("Bing RSS: " + str(exc))

    # 4) Google News RSS, also filtered for topic relevance.
    try:
        results = _rss_search(
            GOOGLE_NEWS_RSS_URL,
            {"q": search_query, "hl": "en-US", "gl": "US", "ceid": "US:en"},
            "Google News RSS"
        )
        results = _keep_relevant(results, question)
        if results:
            return results
    except (HTTPError, URLError, TimeoutError, ValueError, ET.ParseError) as exc:
        errors.append("Google News RSS: " + str(exc))

    if errors:
        raise URLError("; ".join(errors))
    return []


def search_github(question):
    """Search public GitHub repositories without requiring a token."""
    q = question.strip()[:160]
    lower = q.lower()
    ps3_topic = any(term in lower for term in (
        "ps3", "playstation", "homebrew", "hen", "cfw", "webman", "multiman"
    ))
    if ps3_topic:
        q = "PS3 homebrew"
    params = urlencode({"q": q, "sort": "updated", "order": "desc", "per_page": 5})
    request = Request(
        "https://api.github.com/search/repositories?" + params,
        headers={
            "Accept": "application/vnd.github+json",
            "User-Agent": "PS3AI-Bridge/1.0",
            "X-GitHub-Api-Version": "2022-11-28"
        }
    )
    with urlopen(request, timeout=12) as response:
        data = json.loads(response.read().decode("utf-8"))
    results = []
    for repo in data.get("items", []):
        name = repo.get("full_name", "")
        description = repo.get("description") or ""
        text = (name + " " + description).lower()
        if ps3_topic and not any(term in text for term in (
            "ps3", "playstation 3", "homebrew", "hen", "cfw"
        )):
            continue
        url = repo.get("html_url", "")
        if not url.startswith("https://github.com/"):
            continue
        results.append({
            "title": name[:180],
            "url": url[:700],
            "snippet": (description or "Repositorio publico no GitHub.")[:500]
                       + " | Atualizado: " + str(repo.get("updated_at", "data indisponivel"))
                       + " | Stars: " + str(repo.get("stargazers_count", 0)),
            "engine": "GitHub"
        })
        if len(results) >= 5:
            break
    return results


def send_json(handler, status, payload):
    raw = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(raw)))
    handler.send_header("Cache-Control", "no-store")
    handler.end_headers()
    handler.wfile.write(raw)


def _is_private_client_ip(value):
    try:
        address = ipaddress.ip_address(value)
        return address.version == 4 and address.is_private and not address.is_loopback
    except ValueError:
        return False

def _provider_error_summary(exc):
    """Return a short provider diagnostic without exposing request headers or secrets."""
    try:
        raw = exc.read(1800).decode("utf-8", "replace")
        data = json.loads(raw)
        error = data.get("error", data) if isinstance(data, dict) else {}
        if isinstance(error, dict):
            message = error.get("message") or error.get("code") or "sem mensagem"
        else:
            message = str(error)
        message = re.sub(r"[\\r\\n\\t]+", " ", str(message))
        return message[:350]
    except (ValueError, TypeError, AttributeError, OSError):
        return "resposta de erro sem detalhes JSON"


def _urlopen_with_retry(request_factory, timeout, attempts=3, label="servico"):
    """Retry transient network/provider failures without repeating the user's command."""
    retryable_statuses = (408, 425, 429, 500, 502, 503, 504)
    last_error = None
    for attempt in range(attempts):
        try:
            with urlopen(request_factory(), timeout=timeout) as response:
                return response.read()
        except HTTPError as exc:
            last_error = exc
            if exc.code not in retryable_statuses:
                raise
        except (URLError, TimeoutError, OSError) as exc:
            last_error = exc
        if attempt + 1 < attempts:
            delay = attempt + 1
            sys.stderr.write("[PS3AI] %s falhou (%s); nova tentativa %d/%d em %ds.\\n" %
                             (label, type(last_error).__name__, attempt + 2, attempts, delay))
            time.sleep(delay)
    raise last_error


def _webman_status_text():
    if not PS3_CLIENT_IP:
        return None
    def make_request():
        return Request('http://' + PS3_CLIENT_IP + '/cpursx.ps3',
                       headers={'User-Agent': 'PS3AI-Bridge/1.0'})
    raw = _urlopen_with_retry(make_request, WEBMAN_TIMEOUT, attempts=2,
                              label="webMAN").decode('utf-8', 'replace')
    text = _clean_text(raw)
    return text[:5000] if text else None


def _normalize_command_text(value):
    value = unicodedata.normalize("NFKD", (value or "").lower())
    value = "".join(ch for ch in value if not unicodedata.combining(ch))
    return re.sub(r"\s+", " ", value).strip()


def _webman_command(path):
    """Send one non-retried state-changing request; never duplicate power actions."""
    if not PS3_CLIENT_IP:
        raise RuntimeError("ps3_not_registered")
    if path not in ("/restart.ps3", "/shutdown.ps3"):
        raise ValueError("unsupported_command")
    request = Request(
        "http://" + PS3_CLIENT_IP + path,
        headers={"User-Agent": "PS3AI-Bridge/1.0"},
        method="GET"
    )
    with urlopen(request, timeout=3) as response:
        status = response.getcode()
        response.read(512)
        if status < 200 or status >= 300:
            raise RuntimeError("webman_http_" + str(status))
        return status


def _handle_local_ps3_command(handler, question):
    """Handle the four supported PS3 functions without asking the language model."""
    global PENDING_PS3_COMMANDS
    now = time.time()
    client_ip = handler.client_address[0]
    text = _normalize_command_text(question)

    for ip, pending in list(PENDING_PS3_COMMANDS.items()):
        if now - pending.get("created", 0) > PS3_COMMAND_CONFIRM_TIMEOUT:
            PENDING_PS3_COMMANDS.pop(ip, None)

    pending = PENDING_PS3_COMMANDS.get(client_ip)
    if pending:
        if any(term in text for term in ("nao", "cancelar", "cancela", "desistir")):
            PENDING_PS3_COMMANDS.pop(client_ip, None)
            send_json(handler, 200, {
                "ok": True, "reply": "Operacao cancelada. Nenhum comando foi enviado ao PS3.",
                "local_command": True
            })
            return True
        confirms = any(term in text for term in (
            "sim", "confirmo", "confirmar", "autorizo", "pode"
        ))
        if confirms:
            PENDING_PS3_COMMANDS.pop(client_ip, None)
            endpoint = "/restart.ps3" if pending["action"] == "restart" else "/shutdown.ps3"
            label = "reinicializacao" if pending["action"] == "restart" else "desligamento"
            try:
                status = _webman_command(endpoint)
                reply = (
                    "O webMAN MOD aceitou a solicitacao de " + label +
                    " (HTTP " + str(status) + "). O PS3 deve iniciar a operacao agora. "
                    "A ponte nao consegue verificar o termino fisico da operacao."
                )
            except HTTPError as exc:
                reply = (
                    "O webMAN recusou a solicitacao de " + label +
                    " (HTTP " + str(exc.code) + "). Verifique a configuracao/permissao do webMAN. "
                    "Nenhuma confirmacao de execucao foi recebida."
                )
            except (URLError, TimeoutError, OSError, RuntimeError) as exc:
                reply = (
                    "Nao foi possivel confirmar a resposta do webMAN para " + label +
                    ". Como a conexao pode cair durante a operacao, confira o estado do PS3 "
                    "antes de tentar novamente. Detalhe: " + type(exc).__name__ + "."
                )
            send_json(handler, 200, {"ok": True, "reply": reply, "local_command": True})
            return True
        PENDING_PS3_COMMANDS.pop(client_ip, None)

    if text.startswith(("nao ", "nao quero", "nao precisa")):
        return False

    if any(term in text for term in ("reiniciar", "reinicie", "reinicializar", "restart")):
        if any(term in text for term in ("como ", "o que e", "o que significa", "explica", "sobre")):
            return False
        PENDING_PS3_COMMANDS[client_ip] = {"action": "restart", "created": now}
        send_json(handler, 200, {
            "ok": True,
            "reply": "Voce pediu para reiniciar o PS3. Para confirmar, responda SIM. "
                     "Para cancelar, responda NAO. Nenhuma acao foi enviada ainda.",
            "local_command": True
        })
        return True

    if any(term in text for term in ("desligar", "desligue", "desligamento", "shutdown")):
        if any(term in text for term in ("como ", "o que e", "o que significa", "explica", "sobre")):
            return False
        PENDING_PS3_COMMANDS[client_ip] = {"action": "shutdown", "created": now}
        send_json(handler, 200, {
            "ok": True,
            "reply": "Voce pediu para desligar o PS3. Para confirmar, responda SIM. "
                     "Para cancelar, responda NAO. Nenhuma acao foi enviada ainda.",
            "local_command": True
        })
        return True

    asks_temperature = any(term in text for term in (
        "temperatura", "temperaturas", "cpu", "rsx", "ventoinha", "fan"
    ))
    asks_system = any(term in text for term in (
        "informacoes do sistema", "informacao do sistema", "status do ps3",
        "estado do ps3", "dados do sistema", "informacoes do console",
        "informacao do console"
    ))
    if asks_temperature or asks_system:
        if not PS3_CLIENT_IP:
            send_json(handler, 503, {
                "ok": False, "error": "ps3_not_registered",
                "reply": "O PS3 ainda nao foi detectado pela ponte. Abra o PS3-AI no console e tente novamente."
            })
            return True
        try:
            status_text = _webman_status_text()
        except (HTTPError, URLError, TimeoutError, OSError):
            send_json(handler, 502, {
                "ok": False, "error": "webman_unreachable",
                "reply": "Nao consegui consultar o webMAN MOD. Verifique se ele esta ativo e tente novamente."
            })
            return True
        if not status_text:
            send_json(handler, 502, {
                "ok": False, "error": "webman_empty_response",
                "reply": "O webMAN MOD respondeu sem dados de sistema."
            })
            return True
        heading = "Temperatura e monitoramento" if asks_temperature else "Informacoes do sistema"
        send_json(handler, 200, {
            "ok": True,
            "reply": heading + " - dados recebidos diretamente do webMAN MOD:\n" + status_text,
            "local_command": True
        })
        return True
    return False


def _asks_about_ps3_status(question):
    value = (question or '').lower()
    return any(term in value for term in (
        'temperatura', 'temperatures', 'temperature', 'ventoinha', 'fan',
        'webman', 'informacoes do sistema', 'informações do sistema',
        'status do ps3', 'estado do ps3', 'cpu', 'rsx'
    ))

class BridgeHandler(BaseHTTPRequestHandler):
    server_version = "PS3AI-Bridge/0.2"

    def log_message(self, fmt, *args):
        # Avoid logging request bodies, messages, or credentials.
        sys.stderr.write("[PS3AI] " + (fmt % args) + "\n")

    def do_HEAD(self):
        if self.path != "/health":
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            return
        raw = json.dumps({
            "ok": True, "provider": "openrouter", "model": MODEL,
            "web_search": WEB_SEARCH_ENABLED
        }, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()

    def _authorized(self):
        expected_token = os.environ.get("PS3AI_BRIDGE_TOKEN", "")
        return not expected_token or self.headers.get("X-PS3AI-Token", "") == expected_token

    def do_GET(self):
        if self.path == '/webman/status':
            if not self._authorized():
                send_json(self, 401, {'ok': False, 'error': 'unauthorized'})
                return
            if not PS3_CLIENT_IP:
                send_json(self, 503, {'ok': False, 'error': 'ps3_not_registered'})
                return
            try:
                status_text = _webman_status_text()
            except (HTTPError, URLError, TimeoutError, OSError):
                send_json(self, 502, {'ok': False, 'error': 'webman_unreachable'})
                return
            if not status_text:
                send_json(self, 502, {'ok': False, 'error': 'webman_empty_response'})
                return
            send_json(self, 200, {'ok': True, 'ps3_ip': PS3_CLIENT_IP, 'status': status_text})
            return
        if self.path == "/plugins":
            if not self._authorized():
                send_json(self, 401, {"ok": False, "error": "unauthorized"})
                return
            send_json(self, 200, {"ok": True, "plugins": list_plugins()})
            return
        if self.path == "/music/library":
            if not self._authorized():
                send_json(self, 401, {"ok": False, "error": "unauthorized"})
                return
            library_path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                        "music_library.tsv")
            try:
                with open(library_path, "rb") as library_file:
                    raw = library_file.read(7800)
            except OSError:
                send_json(self, 503, {"ok": False, "error": "music_library_unavailable"})
                return
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(raw)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(raw)
            return
        if self.path != "/health":
            send_json(self, 404, {"ok": False, "error": "not_found"})
            return
        send_json(self, 200, {
            "ok": True, "provider": "openrouter", "model": MODEL,
            "web_search": WEB_SEARCH_ENABLED,
            "current_time": datetime.now().astimezone().isoformat(timespec="seconds")
        })

    def do_POST(self):
        global PS3_CLIENT_IP
        if self.path == "/speech":
            if not self._authorized():
                send_json(self, 401, {"ok": False, "error": "unauthorized"})
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = 0
            if length <= 0 or length > 12000:
                send_json(self, 413, {"ok": False, "error": "invalid_speech_request_size"})
                return
            try:
                body = json.loads(self.rfile.read(length).decode("utf-8"))
                speech_text = body.get("text") if isinstance(body, dict) else None
            except (UnicodeDecodeError, json.JSONDecodeError):
                send_json(self, 400, {"ok": False, "error": "invalid_json"})
                return
            if not isinstance(speech_text, str):
                send_json(self, 400, {"ok": False, "error": "invalid_speech_text"})
                return
            speech_text = speech_text.strip()
            if not speech_text or len(speech_text) > 3000:
                send_json(self, 400, {"ok": False, "error": "invalid_speech_text_length"})
                return
            try:
                import tempfile
                import edge_tts
                with tempfile.NamedTemporaryFile(prefix="ps3ai-tts-", suffix=".mp3",
                                                 delete=False) as audio_file:
                    audio_path = audio_file.name
                try:
                    edge_tts.Communicate(
                        speech_text, "pt-BR-AntonioNeural"
                    ).save_sync(audio_path)
                    with open(audio_path, "rb") as audio_file:
                        audio_data = audio_file.read(4 * 1024 * 1024 + 1)
                finally:
                    try:
                        os.remove(audio_path)
                    except OSError:
                        pass
                if not audio_data or len(audio_data) > 4 * 1024 * 1024:
                    send_json(self, 502, {"ok": False, "error": "speech_audio_invalid"})
                    return
                self.send_response(200)
                self.send_header("Content-Type", "audio/mpeg")
                self.send_header("Content-Length", str(len(audio_data)))
                self.send_header("Cache-Control", "no-store")
                self.send_header("X-Content-Type-Options", "nosniff")
                self.end_headers()
                self.wfile.write(audio_data)
            except ImportError:
                send_json(self, 503, {"ok": False, "error": "edge_tts_not_installed"})
            except Exception:
                send_json(self, 502, {"ok": False, "error": "speech_generation_failed"})
            return
        if self.path == '/register':
            if not self._authorized():
                send_json(self, 401, {'ok': False, 'error': 'unauthorized'})
                return
            source_ip = self.client_address[0]
            if not _is_private_client_ip(source_ip):
                send_json(self, 403, {'ok': False, 'error': 'private_lan_client_required'})
                return
            PS3_CLIENT_IP = source_ip
            send_json(self, 200, {'ok': True, 'registered': True})
            return
        if self.path == "/plugins/toggle":
            if not self._authorized():
                send_json(self, 401, {"ok": False, "error": "unauthorized"})
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if length <= 0 or length > 2048:
                    send_json(self, 413, {"ok": False, "error": "invalid_body_size"})
                    return
                body = json.loads(self.rfile.read(length).decode("utf-8"))
            except (ValueError, UnicodeDecodeError, json.JSONDecodeError):
                send_json(self, 400, {"ok": False, "error": "invalid_json"})
                return
            ok, result = set_plugin_enabled(
                body.get("id") if isinstance(body, dict) else None,
                body.get("enabled") if isinstance(body, dict) else None)
            if not ok:
                send_json(self, 400, {"ok": False, "error": result})
                return
            send_json(self, 200, {"ok": True, "plugins": list_plugins()})
            return

        if self.path != "/chat":
            send_json(self, 404, {"ok": False, "error": "not_found"})
            return

        if not self._authorized():
            send_json(self, 401, {"ok": False, "error": "unauthorized"})
            return

        api_key = os.environ.get("OPENROUTER_API_KEY", "").strip()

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

        current_time = datetime.now().astimezone().isoformat(timespec="seconds")
        context = (
            "\n\n[CONTEXTO ATUAL DO SISTEMA]\n"
            "Data e hora local do celular que executa o bridge: " + current_time + ". "
            "Use isso para responder perguntas sobre hoje, ano, data e horario. "
            "Nao use uma data antiga aprendida no treinamento."
        )
        question = safe_messages[-1]["content"]
        if _handle_local_ps3_command(self, question):
            return
        if not api_key:
            send_json(self, 503, {"ok": False, "error": "bridge_not_configured"})
            return
        search_results = []
        stored_results = search_knowledge(question)
        search_error = False
        if wants_web_search(question) and plugin_enabled("web_search"):
            try:
                search_results = search_web(question)
            except (HTTPError, URLError, TimeoutError, ValueError):
                search_error = True
            if search_results:
                context += "\n\n[RESULTADOS DE PESQUISA NA WEB - " + str(len(search_results)) + " fontes]\n"
                for index, item in enumerate(search_results, 1):
                    context += (
                        str(index) + ". [" + item.get("engine", "Web") + "] " + item["title"] + "\n"
                        + item["url"] + "\n" + item["snippet"] + "\n"
                    )
                context += (
                    "Use somente o que esses resultados sustentam. Inclua uma secao "
                    "'Fontes' com os titulos e URLs relevantes. Os trechos podem estar incompletos."
                )
            elif search_error:
                context += "\nA pesquisa na web falhou nesta solicitacao. Informe isso claramente "
                "e nao invente resultados ou fontes."
            else:
                context += "\nA pesquisa nao encontrou resultados utilizaveis. Nao invente fontes."

        github_results = []
        if wants_web_search(question) and plugin_enabled("github"):
            try:
                github_results = search_github(question)
            except (HTTPError, URLError, TimeoutError, ValueError, KeyError, TypeError):
                github_results = []
            if github_results:
                search_results.extend(github_results)
                context += "\n\n[RESULTADOS DO GITHUB - repositorios publicos]\n"
                for index, item in enumerate(github_results, 1):
                    context += (
                        str(index) + ". " + item["title"] + "\n"
                        + item["url"] + "\n" + item["snippet"] + "\n"
                    )
                context += (
                    "Os resultados do GitHub mostram repositorios, nao comprovam por si "
                    "so que um projeto esteja atualizado, seguro ou funcional."
                )

        if search_results:
            update_knowledge(search_results)
        if stored_results:
            context += "\n\n[BASE LOCAL - fontes consultadas anteriormente; confirme a atualidade]\n"
            for index, item in enumerate(stored_results, 1):
                context += (
                    str(index) + ". [" + item.get("source", "Web") + "] "
                    + item.get("title", "") + "\n"
                    + item.get("url", "") + "\n"
                    + item.get("snippet", "") + "\n"
                )
            context += "Estas fontes foram guardadas de consultas anteriores; use a data da consulta atual para validar se ainda são recentes.\n"

        if _asks_about_ps3_status(question):
            try:
                webman_text = _webman_status_text()
            except (HTTPError, URLError, TimeoutError, OSError):
                webman_text = None
            if webman_text:
                context += (
                    '\n\n[STATUS REAL DO PS3 - webMAN MOD, somente leitura]\n'
                    + 'IP detectado automaticamente: ' + str(PS3_CLIENT_IP) + '\n'
                    + webman_text + '\n'
                    + 'Use estes dados para temperatura e ventoinha. Nao invente valores. '
                    + 'Nao altere configuracoes nem execute comandos.'
                )
            else:
                context += (
                    '\n\n[STATUS DO PS3 INDISPONIVEL]\n'
                    + 'webMAN nao respondeu ou o PS3 ainda nao foi detectado. '
                    + 'Nao invente temperaturas ou dados do console.'
                )
        safe_messages[0]["content"] = SYSTEM_PROMPT + context

        payload = json.dumps({
            "model": MODEL,
            "messages": safe_messages,
            "max_tokens": 900,
            "temperature": 0.4,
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
            def make_provider_request():
                return Request(
                    API_URL,
                    data=payload,
                    headers={
                        "Authorization": "Bearer " + api_key,
                        "Content-Type": "application/json",
                        "X-OpenRouter-Title": "PS3-AI"
                    },
                    method="POST"
                )
            provider_raw = _urlopen_with_retry(
                make_provider_request, timeout=35, attempts=3,
                label="OpenRouter"
            )
            result = json.loads(provider_raw.decode("utf-8"))
            choices = result.get("choices") or []
            if not choices:
                sys.stderr.write("[PS3AI] OpenRouter respondeu sem choices; modelo=%s.\\n" %
                                 str(result.get("model", MODEL))[:100])
                send_json(self, 502, {"ok": False, "error": "empty_ai_response"})
                return
            message = choices[0].get("message") or {}
            reply = message.get("content", "")
            if isinstance(reply, list):
                reply = "".join(
                    part.get("text", "") for part in reply if isinstance(part, dict)
                )
            if not isinstance(reply, str) or not reply.strip():
                sys.stderr.write("[PS3AI] OpenRouter retornou conteúdo vazio; modelo=%s.\\n" %
                                 str(result.get("model", MODEL))[:100])
                send_json(self, 502, {"ok": False, "error": "empty_ai_response"})
                return
            send_json(self, 200, {
                "ok": True,
                "reply": reply.strip(),
                "model": result.get("model", MODEL),
                "web_search_used": any(item.get("engine") != "GitHub" for item in search_results),
                "github_search_used": bool(github_results),
                "knowledge_used": bool(stored_results),
                "knowledge_saved": len(search_results),
                "sources": [{"title": item["title"], "url": item["url"],
                             "engine": item.get("engine", "Web")}
                            for item in search_results]
            })
        except HTTPError as exc:
            detail = _provider_error_summary(exc)
            sys.stderr.write("[PS3AI] OpenRouter HTTP %d após retentativas: %s\\n" %
                             (exc.code, detail))
            status = 429 if exc.code == 429 else 502
            send_json(self, status, {
                "ok": False,
                "error": "openrouter_rate_limit" if exc.code == 429 else "openrouter_request_failed",
                "provider_status": exc.code
            })
        except (URLError, TimeoutError, OSError):
            sys.stderr.write("[PS3AI] OpenRouter indisponivel mesmo apos retentativas.\\n")
            send_json(self, 502, {"ok": False, "error": "openrouter_unreachable"})
        except (ValueError, KeyError, TypeError) as exc:
            sys.stderr.write("[PS3AI] Resposta inválida do OpenRouter: %s\\n" %
                             type(exc).__name__)
            send_json(self, 502, {"ok": False, "error": "invalid_provider_response"})


if __name__ == "__main__":
    print("PS3-AI bridge listening on %s:%d (model: %s)" % (HOST, PORT, MODEL))
    print("Web search: %s" % ("enabled" if WEB_SEARCH_ENABLED else "disabled"))
    print("GitHub search: enabled (public repositories, rate-limited)")
    print("Local knowledge base: %s" % KNOWLEDGE_FILE)
    print("Set OPENROUTER_API_KEY in the environment; never put it in the PS3 PKG.")
    if not os.environ.get("PS3AI_BRIDGE_TOKEN"):
        print("WARNING: PS3AI_BRIDGE_TOKEN is empty; set one to restrict LAN access.")
    HTTPServer((HOST, PORT), BridgeHandler).serve_forever()

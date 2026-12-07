#!/usr/bin/env python3
"""LAN bridge between PS3-AI, OpenRouter and optional live web search."""
import json
import os
import html
import xml.etree.ElementTree as ET
import re
import sys
from datetime import datetime
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.error import HTTPError, URLError
from urllib.parse import parse_qs, urlencode, urlparse
from urllib.request import Request, urlopen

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
    "github", "gemini", "repositorio", "repositório", "codigo fonte", "código fonte",
    "irisman", "brewology", "firmware do ps3", "desbloqueio do ps3"
)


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

    # 1) DuckDuckGo HTML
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

    # 2) Bing RSS, accepting only hits related to the requested subject.
    try:
        results = _rss_search(BING_RSS_URL, {"q": search_query}, "Bing RSS")
        results = _keep_relevant(results, question)
        if results:
            return results
    except (HTTPError, URLError, TimeoutError, ValueError, ET.ParseError) as exc:
        errors.append("Bing RSS: " + str(exc))

    # 3) Google News RSS, also filtered for topic relevance.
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


def consult_gemini(question, research_context):
    """Ask Gemini for an independent analysis; the key stays on the bridge device."""
    api_key = os.environ.get("GEMINI_API_KEY", "").strip()
    if not api_key:
        return None
    model = os.environ.get("GEMINI_MODEL", "gemini-3.5-flash-lite").strip()
    prompt = (
        "Voce e uma segunda IA consultada pelo PS3-AI. Responda em portugues. "
        "Analise a pergunta e, se houver, os resultados de pesquisa fornecidos. "
        "Separe fatos confirmados de suposicoes, nao invente fontes nem datas e "
        "avise se os resultados nao forem suficientes. Seja conciso.\n\n"
        "PERGUNTA DO USUARIO:\n" + question[:3000] +
        "\n\nCONTEXTO E RESULTADOS DISPONIVEIS:\n" + research_context[-9000:]
    )
    payload = json.dumps({
        "contents": [{"parts": [{"text": prompt}]}],
        "generationConfig": {"temperature": 0.3, "maxOutputTokens": 500}
    }).encode("utf-8")
    request = Request(
        "https://generativelanguage.googleapis.com/v1beta/models/"
        + model + ":generateContent",
        data=payload,
        headers={
            "x-goog-api-key": api_key,
            "Content-Type": "application/json"
        },
        method="POST"
    )
    try:
        with urlopen(request, timeout=45) as response:
            data = json.loads(response.read().decode("utf-8"))
        candidates = data.get("candidates") or []
        if not candidates:
            return None
        parts = ((candidates[0].get("content") or {}).get("parts") or [])
        answer = "".join(
            part.get("text", "") for part in parts if isinstance(part, dict)
        ).strip()
        return answer[:5000] or None
    except (HTTPError, URLError, TimeoutError, ValueError, KeyError, TypeError):
        return None


def send_json(handler, status, payload):
    raw = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(raw)))
    handler.send_header("Cache-Control", "no-store")
    handler.end_headers()
    handler.wfile.write(raw)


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

    def do_GET(self):
        if self.path != "/health":
            send_json(self, 404, {"ok": False, "error": "not_found"})
            return
        send_json(self, 200, {
            "ok": True, "provider": "openrouter", "model": MODEL,
            "web_search": WEB_SEARCH_ENABLED,
            "current_time": datetime.now().astimezone().isoformat(timespec="seconds")
        })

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

        current_time = datetime.now().astimezone().isoformat(timespec="seconds")
        context = (
            "\n\n[CONTEXTO ATUAL DO SISTEMA]\n"
            "Data e hora local do celular que executa o bridge: " + current_time + ". "
            "Use isso para responder perguntas sobre hoje, ano, data e horario. "
            "Nao use uma data antiga aprendida no treinamento."
        )
        question = safe_messages[-1]["content"]
        search_results = []
        search_error = False
        if wants_web_search(question):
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
        if wants_web_search(question):
            try:
                github_results = search_github(question)
            except (HTTPError, URLError, TimeoutError, ValueError, KeyError, TypeError):
                github_results = []
            if github_results:
                search_results.extend(github_results)
                context += "\\n\\n[RESULTADOS DO GITHUB - repositorios publicos]\\n"
                for index, item in enumerate(github_results, 1):
                    context += (
                        str(index) + ". " + item["title"] + "\\n"
                        + item["url"] + "\\n" + item["snippet"] + "\\n"
                    )
                context += (
                    "Os resultados do GitHub mostram repositorios, nao comprovam por si "
                    "so que um projeto esteja atualizado, seguro ou funcional."
                )

        gemini_reply = consult_gemini(question, context)
        if gemini_reply:
            context += (
                "\\n\\n[SEGUNDA ANALISE DO GEMINI - modelo "
                + os.environ.get("GEMINI_MODEL", "gemini-3.5-flash-lite")
                + "]\\n" + gemini_reply
                + "\\nConsidere esta analise como uma segunda opiniao, "
                "compare-a com as fontes e corrija divergencias antes de responder."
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
            with urlopen(request, timeout=60) as response:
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
                "model": result.get("model", MODEL),
                "web_search_used": any(item.get("engine") != "GitHub" for item in search_results),
                "github_search_used": bool(github_results),
                "gemini_used": bool(gemini_reply),
                "gemini_model": os.environ.get("GEMINI_MODEL", "gemini-3.5-flash-lite") if gemini_reply else None,
                "sources": [{"title": item["title"], "url": item["url"],
                             "engine": item.get("engine", "Web")}
                            for item in search_results]
            })
        except HTTPError as exc:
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
    print("Web search: %s" % ("enabled" if WEB_SEARCH_ENABLED else "disabled"))
    print("GitHub search: enabled (public repositories, rate-limited)")
    print("Gemini: %s" % ("enabled" if os.environ.get("GEMINI_API_KEY") else "not configured"))
    print("Set OPENROUTER_API_KEY in the environment; never put it in the PS3 PKG.")
    if not os.environ.get("PS3AI_BRIDGE_TOKEN"):
        print("WARNING: PS3AI_BRIDGE_TOKEN is empty; set one to restrict LAN access.")
    HTTPServer((HOST, PORT), BridgeHandler).serve_forever()

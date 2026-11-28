#!/usr/bin/env python3
"""Локальный MCP-сервер для выхода в интернет (поиск + чтение страниц)."""

import random

import httpx
from bs4 import BeautifulSoup
from duckduckgo_search import DDGS
try:
    from mcp.server.mcpserver import MCPServer as FastMCP
except ImportError:
    from mcp.server.fastmcp import FastMCP

mcp = FastMCP("web-access")


@mcp.tool()
def web_search(query: str, max_results: int = 5) -> str:
    """Поиск актуальной информации в интернете через DuckDuckGo."""
    with DDGS() as ddgs:
        results = list(ddgs.text(query, max_results=max_results))
    if not results:
        return "Ничего не найдено."
    lines = []
    for i, r in enumerate(results, 1):
        lines.append(f"{i}. {r.get('title', '')}\n   URL: {r.get('href', '')}\n   {r.get('body', '')}")
    return "\n".join(lines)


@mcp.tool()
async def fetch_page(url: str, max_chars: int = 4000) -> str:
    """Скачивает веб-страницу и возвращает очищенный текст."""
    async with httpx.AsyncClient(follow_redirects=True, timeout=15.0) as client:
        resp = await client.get(url, headers={"User-Agent": "Mozilla/5.0"})
        resp.raise_for_status()
    soup = BeautifulSoup(resp.text, "html.parser")
    for tag in soup(["script", "style", "noscript"]):
        tag.decompose()
    text = " ".join(soup.get_text(separator=" ").split())
    return text[:max_chars]


@mcp.tool()
def random_number(min_val: int = 1, max_val: int = 100) -> str:
    """Возвращает случайное целое число в диапазоне от min_val до max_val включительно."""
    if min_val > max_val:
        min_val, max_val = max_val, min_val
    return str(random.randint(min_val, max_val))


if __name__ == "__main__":
    mcp.run(transport="stdio")

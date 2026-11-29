#!/usr/bin/env python3
"""Локальный MCP-сервер для выхода в интернет (поиск + чтение страниц)."""

import os
import random
import sqlite3
from datetime import datetime
from pathlib import Path

import httpx
from bs4 import BeautifulSoup
from dotenv import load_dotenv
try:
    from ddgs import DDGS
except ImportError:
    from duckduckgo_search import DDGS
try:
    from mcp.server.mcpserver import MCPServer as FastMCP
except ImportError:
    from mcp.server.fastmcp import FastMCP

mcp = FastMCP("web-access")
DB_PATH = Path(__file__).resolve().parent.parent / "data" / "assistant.db"
load_dotenv(Path(__file__).resolve().parent.parent / ".env")


def _get_db() -> sqlite3.Connection:
    DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    conn = sqlite3.connect(DB_PATH)
    conn.execute(
        "CREATE TABLE IF NOT EXISTS reminders (id INTEGER PRIMARY KEY AUTOINCREMENT, text TEXT NOT NULL, trigger_at TEXT NOT NULL, created_at TEXT NOT NULL)"
    )
    conn.execute(
        "CREATE TABLE IF NOT EXISTS memories (id INTEGER PRIMARY KEY AUTOINCREMENT, fact TEXT NOT NULL, created_at TEXT NOT NULL)"
    )
    conn.commit()
    return conn


@mcp.tool()
def web_search(query: str, max_results: int = 5) -> str:
    """Поиск актуальной информации в интернете."""
    results = []
    last_err = None
    for backend in ("auto", "yahoo", "wikipedia", "duckduckgo"):
        try:
            with DDGS(timeout=10) as ddgs:
                results = list(ddgs.text(query, backend=backend, max_results=max_results))
            if results:
                break
        except Exception as e:
            last_err = f"{type(e).__name__}: {e}"
    if not results:
        return f"Ничего не найдено ({last_err})." if last_err else "Ничего не найдено."
    lines = []
    for i, r in enumerate(results, 1):
        lines.append(f"{i}. {r.get('title', '')}\n   URL: {r.get('href', '')}\n   {r.get('body', '')}")
    return "\n".join(lines)


@mcp.tool()
async def fetch_page(url: str, max_chars: int = 4000) -> str:
    """Скачивает веб-страницу и возвращает очищенный текст."""
    try:
        async with httpx.AsyncClient(follow_redirects=True, timeout=15.0) as client:
            resp = await client.get(url, headers={"User-Agent": "Mozilla/5.0"})
            resp.raise_for_status()
        soup = BeautifulSoup(resp.text, "html.parser")
        for tag in soup(["script", "style", "noscript"]):
            tag.decompose()
        text = " ".join(soup.get_text(separator=" ").split())
        return text[:max_chars]
    except Exception as e:
        return f"Ошибка загрузки страницы: {type(e).__name__}: {e}"


@mcp.tool()
def random_number(min_val: int = 1, max_val: int = 100) -> str:
    """Возвращает случайное целое число в диапазоне от min_val до max_val включительно."""
    if min_val > max_val:
        min_val, max_val = max_val, min_val
    return str(random.randint(min_val, max_val))


@mcp.tool()
async def get_weather(city: str) -> str:
    """Возвращает текущую погоду в указанном городе через Open-Meteo."""
    try:
        transport = httpx.AsyncHTTPTransport(local_address="0.0.0.0")
        async with httpx.AsyncClient(timeout=15.0, transport=transport) as client:
            geo = await client.get(
                "https://geocoding-api.open-meteo.com/v1/search",
                params={"name": city, "count": 1, "language": "ru", "format": "json"},
            )
            geo.raise_for_status()
            results = geo.json().get("results") or []
            if not results:
                return f"Город «{city}» не найден."
            place = results[0]
            w = await client.get(
                "https://api.open-meteo.com/v1/forecast",
                params={
                    "latitude": place["latitude"],
                    "longitude": place["longitude"],
                    "current": "temperature_2m,apparent_temperature,wind_speed_10m",
                    "timezone": "auto",
                },
            )
            w.raise_for_status()
            cur = w.json().get("current", {})
        return (
            f"Погода в {place['name']}: {cur.get('temperature_2m')}°C "
            f"(ощущается как {cur.get('apparent_temperature')}°C), "
            f"ветер {cur.get('wind_speed_10m')} км/ч."
        )
    except Exception as e:
        return f"Не удалось получить погоду: {type(e).__name__}: {e}"


@mcp.tool()
def get_current_time() -> str:
    """Возвращает текущую дату, время и день недели."""
    now = datetime.now()
    return now.strftime("%Y-%m-%d %H:%M:%S (%A)")


@mcp.tool()
def set_reminder(text: str, trigger_at: str) -> str:
    """Сохраняет напоминание или будильник. trigger_at — дата/время (например '2026-11-29 09:00')."""
    with _get_db() as conn:
        cur = conn.execute(
            "INSERT INTO reminders (text, trigger_at, created_at) VALUES (?, ?, ?)",
            (text, trigger_at, datetime.now().isoformat()),
        )
        rid = cur.lastrowid
    return f"Напоминание #{rid} сохранено: «{text}» на {trigger_at}."


@mcp.tool()
def list_reminders() -> str:
    """Возвращает список всех активных напоминаний и будильников."""
    with _get_db() as conn:
        rows = conn.execute("SELECT id, text, trigger_at FROM reminders ORDER BY trigger_at").fetchall()
    if not rows:
        return "Активных напоминаний нет."
    return "\n".join(f"#{r[0]}: {r[1]} — {r[2]}" for r in rows)


@mcp.tool()
def remember_fact(fact: str) -> str:
    """Сохраняет важный факт о пользователе в долговременную память."""
    with _get_db() as conn:
        conn.execute(
            "INSERT INTO memories (fact, created_at) VALUES (?, ?)",
            (fact, datetime.now().isoformat()),
        )
    return f"Запомнил: {fact}"


@mcp.tool()
def recall_memory(query: str) -> str:
    """Ищет сохранённые факты о пользователе по ключевому слову."""
    with _get_db() as conn:
        rows = conn.execute(
            "SELECT id, fact FROM memories WHERE fact LIKE ? ORDER BY id DESC LIMIT 10",
            (f"%{query}%",),
        ).fetchall()
        if not rows:
            rows = conn.execute("SELECT id, fact FROM memories ORDER BY id DESC LIMIT 5").fetchall()
    if not rows:
        return "В памяти пока ничего нет."
    return "\n".join(f"- {r[1]}" for r in rows)


if __name__ == "__main__":
    mcp.run(transport="stdio")

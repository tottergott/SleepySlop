#!/usr/bin/env python3
"""Локальный MCP-сервер для управления Spotify (может проксироваться через awg-proxy)."""

import os
import socket
import sys
from pathlib import Path

from dotenv import load_dotenv

try:
    from mcp.server.mcpserver import MCPServer as FastMCP
except ImportError:
    from mcp.server.fastmcp import FastMCP

ROOT_DIR = Path(__file__).resolve().parent.parent
load_dotenv(ROOT_DIR / ".env")
CACHE_PATH = ROOT_DIR / "data" / ".spotify_cache"

mcp = FastMCP("spotify")


def _get_iface_ip(ifname: str = "awg0") -> str | None:
    try:
        import fcntl, struct
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        return socket.inet_ntoa(
            fcntl.ioctl(s.fileno(), 0x8915, struct.pack("256s", ifname.encode()[:15]))[20:24]
        )
    except Exception:
        return None


def _force_ipv4():
    import urllib3.util.connection as urllib3_cn

    urllib3_cn.allowed_gai_family = lambda: socket.AF_INET
    awg_ip = _get_iface_ip("awg0")
    if awg_ip and not getattr(urllib3_cn, "_awg_patched", False):
        orig_create = urllib3_cn.create_connection

        def _create_via_awg(address, timeout=socket._GLOBAL_DEFAULT_TIMEOUT, source_address=None, socket_options=None):
            return orig_create(address, timeout=timeout, source_address=source_address or (awg_ip, 0), socket_options=socket_options)

        urllib3_cn.create_connection = _create_via_awg
        urllib3_cn._awg_patched = True


def _get_spotify(open_browser: bool = False):
    import spotipy
    from spotipy.oauth2 import SpotifyOAuth

    _force_ipv4()
    cid = os.getenv("SPOTIPY_CLIENT_ID")
    csec = os.getenv("SPOTIPY_CLIENT_SECRET")
    if not cid or not csec:
        raise RuntimeError("Не заданы SPOTIPY_CLIENT_ID / SPOTIPY_CLIENT_SECRET в .env")
    CACHE_PATH.parent.mkdir(parents=True, exist_ok=True)
    return spotipy.Spotify(
        auth_manager=SpotifyOAuth(
            client_id=cid,
            client_secret=csec,
            redirect_uri=os.getenv("SPOTIPY_REDIRECT_URI", "http://127.0.0.1:8888/callback"),
            scope="user-read-playback-state user-modify-playback-state user-read-currently-playing",
            cache_path=str(CACHE_PATH),
            open_browser=open_browser,
            requests_timeout=15,
        ),
        requests_timeout=15,
    )


@mcp.tool()
def spotify_play(query: str) -> str:
    """Ищет трек в Spotify и включает воспроизведение на активном устройстве."""
    try:
        sp = _get_spotify()
        res = sp.search(q=query, type="track", limit=1)
        items = res.get("tracks", {}).get("items", [])
        if not items:
            return f"Трек «{query}» не найден в Spotify."
        track = items[0]
        sp.start_playback(uris=[track["uri"]])
        artists = ", ".join(a["name"] for a in track["artists"])
        return f"Включил: {artists} — {track['name']}"
    except Exception as e:
        return f"Ошибка Spotify: {e}"


@mcp.tool()
def spotify_pause() -> str:
    """Ставит воспроизведение Spotify на паузу."""
    try:
        _get_spotify().pause_playback()
        return "Воспроизведение поставлено на паузу."
    except Exception as e:
        return f"Ошибка Spotify: {e}"


@mcp.tool()
def spotify_next() -> str:
    """Переключает на следующий трек в Spotify."""
    try:
        _get_spotify().next_track()
        return "Переключил на следующий трек."
    except Exception as e:
        return f"Ошибка Spotify: {e}"


@mcp.tool()
def spotify_current() -> str:
    """Возвращает текущий играющий трек в Spotify."""
    try:
        cur = _get_spotify().currently_playing()
        if not cur or not cur.get("item"):
            return "Сейчас ничего не играет."
        item = cur["item"]
        artists = ", ".join(a["name"] for a in item["artists"])
        return f"Сейчас играет: {artists} — {item['name']}"
    except Exception as e:
        return f"Ошибка Spotify: {e}"


@mcp.tool()
def spotify_queue(query: str) -> str:
    """Ищет трек в Spotify и добавляет его в очередь воспроизведения."""
    try:
        sp = _get_spotify()
        res = sp.search(q=query, type="track", limit=1)
        items = res.get("tracks", {}).get("items", [])
        if not items:
            return f"Трек «{query}» не найден в Spotify."
        track = items[0]
        sp.add_to_queue(track["uri"])
        artists = ", ".join(a["name"] for a in track["artists"])
        return f"Добавил в очередь: {artists} — {track['name']}"
    except Exception as e:
        return f"Ошибка Spotify: {e}"


if __name__ == "__main__":
    if "--test" in sys.argv:
        import time, requests
        _force_ipv4()
        time.sleep(2)
        print("IP:", requests.get("https://api.ipify.org", timeout=10).text, flush=True)
    elif "--auth" in sys.argv:
        sp = _get_spotify(open_browser=False)
        auth_url = sp.auth_manager.get_authorize_url()
        print("\n1. Откройте ссылку в браузере:\n", auth_url, "\n", flush=True)
        redirect_response = input("2. Вставьте полный callback URL (http://127.0.0.1:8888/callback?code=...): ").strip()
        code = sp.auth_manager.parse_response_code(redirect_response)
        print("3. Обмениваю code на токен (через IPv4)...", flush=True)
        sp.auth_manager.get_access_token(code, as_dict=False)
        print("4. Проверяю воспроизведение Spotify...", flush=True)
        pb = sp.current_playback()
        dev = (pb or {}).get("device", {}).get("name", "нет активного устройства")
        print("Готово! Активное устройство:", dev, "| кэш:", CACHE_PATH, flush=True)
    else:
        mcp.run(transport="stdio")

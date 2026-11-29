"""MCP-клиент для подключения локальных MCP-серверов к LLM."""

import json
import sys
from contextlib import AsyncExitStack
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

APP_DIR = Path(__file__).resolve().parent
SERVER_SCRIPTS = [
    str(APP_DIR / "mcp_web_server.py"),
    str(APP_DIR / "mcp_spotify_server.py"),
]


class MCPWebClient:
    def __init__(self) -> None:
        self._stack = AsyncExitStack()
        self._tool_to_session: dict[str, ClientSession] = {}
        self.openai_tools: list[dict] = []

    async def start(self) -> None:
        self._tool_to_session.clear()
        self.openai_tools.clear()

        for script in SERVER_SCRIPTS:
            params = StdioServerParameters(command=sys.executable, args=[script])
            read, write = await self._stack.enter_async_context(stdio_client(params))
            session = await self._stack.enter_async_context(ClientSession(read, write))
            await session.initialize()

            listed = await session.list_tools()
            for t in listed.tools:
                self._tool_to_session[t.name] = session
                self.openai_tools.append(
                    {
                        "type": "function",
                        "function": {
                            "name": t.name,
                            "description": t.description or "",
                            "parameters": getattr(t, "input_schema", None) or getattr(t, "inputSchema", {}),
                        },
                    }
                )

    async def call_tool(self, name: str, arguments_json: str) -> str:
        session = self._tool_to_session.get(name)
        if not session:
            return f"Инструмент {name} не найден."
        args = json.loads(arguments_json) if arguments_json else {}
        result = await session.call_tool(name, args)
        parts = [c.text for c in result.content if hasattr(c, "text")]
        return "\n".join(parts) if parts else str(result.content)

    async def stop(self) -> None:
        await self._stack.aclose()

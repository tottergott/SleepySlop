"""MCP-клиент для подключения локальных MCP-серверов к LLM."""

import json
import sys
from contextlib import AsyncExitStack
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

SERVER_SCRIPT = str(Path(__file__).resolve().parent / "mcp_web_server.py")


class MCPWebClient:
    def __init__(self) -> None:
        self._stack = AsyncExitStack()
        self.session: ClientSession | None = None
        self.openai_tools: list[dict] = []

    async def start(self) -> None:
        params = StdioServerParameters(command=sys.executable, args=[SERVER_SCRIPT])
        read, write = await self._stack.enter_async_context(stdio_client(params))
        self.session = await self._stack.enter_async_context(ClientSession(read, write))
        await self.session.initialize()

        listed = await self.session.list_tools()
        self.openai_tools = [
            {
                "type": "function",
                "function": {
                    "name": t.name,
                    "description": t.description or "",
                    "parameters": getattr(t, "input_schema", None) or getattr(t, "inputSchema", {}),
                },
            }
            for t in listed.tools
        ]

    async def call_tool(self, name: str, arguments_json: str) -> str:
        if not self.session:
            return "MCP-сессия не инициализирована."
        args = json.loads(arguments_json) if arguments_json else {}
        result = await self.session.call_tool(name, args)
        parts = [c.text for c in result.content if hasattr(c, "text")]
        return "\n".join(parts) if parts else str(result.content)

    async def stop(self) -> None:
        await self._stack.aclose()

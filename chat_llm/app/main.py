"""Бэкенд голосового ассистента со стримингом токенов, выбором модели, MCP и TTS."""

import base64
import json
import re
from contextlib import asynccontextmanager
from typing import AsyncGenerator

from fastapi import FastAPI, HTTPException
from fastapi.responses import StreamingResponse
from openai import AsyncOpenAI
from pydantic import BaseModel

from app.config import (
    DEFAULT_MODEL,
    DEFAULT_THINKING,
    LLM_BASE_URL,
    TTS_BACKEND,
    TTS_POLICY,
    TTS_VOICE,
    VOICE_CLONING_DIR,
    load_models_config,
)
from app.mcp_client import MCPWebClient
from app.tts import create_tts, iter_sentences

client = AsyncOpenAI(base_url=LLM_BASE_URL, api_key="not-needed")
tts_engine = create_tts(TTS_BACKEND, VOICE_CLONING_DIR, TTS_VOICE, TTS_POLICY)
mcp_client = MCPWebClient()


@asynccontextmanager
async def lifespan(_: FastAPI):
    await mcp_client.start()
    try:
        yield
    finally:
        await mcp_client.stop()


app = FastAPI(title="Voice Assistant LLM Backend", lifespan=lifespan)


class ChatRequest(BaseModel):
    message: str
    model: str | None = None
    system_prompt: str = (
        "Ты голосовой ассистент. Отвечай кратко, естественно и по делу на русском языке. "
        "У тебя ЕСТЬ доступ в интернет через инструменты web_search и fetch_page. "
        "Никогда не отвечай, что у тебя нет доступа к интернету или актуальным данным — "
        "для погоды, новостей, курсов и любых свежих фактов обязательно вызывай web_search."
    )
    thinking: bool | None = None
    use_tools: bool = True
    temperature: float = 0.6


@app.get("/models")
async def list_models():
    models = load_models_config()
    return {
        "default": DEFAULT_MODEL,
        "thinking_default": DEFAULT_THINKING,
        "tools": [t["function"]["name"] for t in mcp_client.openai_tools],
        "available": {k: v["description"] for k, v in models.items()},
    }


async def token_stream(req: ChatRequest) -> AsyncGenerator[str, None]:
    models = load_models_config()
    selected = req.model or DEFAULT_MODEL
    if selected not in models:
        raise HTTPException(status_code=400, detail=f"Неизвестная модель: {selected}")

    enable_thinking = DEFAULT_THINKING if req.thinking is None else req.thinking
    extra_body = {"chat_template_kwargs": {"enable_thinking": enable_thinking}}
    tools = mcp_client.openai_tools if (req.use_tools and mcp_client.openai_tools) else None

    user_content = req.message if enable_thinking else f"/no_think\n{req.message}"
    messages: list[dict] = [
        {"role": "system", "content": req.system_prompt},
        {"role": "user", "content": user_content},
    ]

    # Если включены MCP-инструменты, сначала обрабатываем возможные tool_calls
    if tools:
        for _ in range(3):
            resp = await client.chat.completions.create(
                model=selected,
                messages=messages,
                tools=tools,
                temperature=req.temperature,
                extra_body=extra_body,
                stream=False,
            )
            msg = resp.choices[0].message
            if not msg.tool_calls:
                # Fallback для шаблонов (например YandexGPT), где вызов приходит текстом [TOOL_CALL_START]name\n{json}
                if msg.content and "[TOOL_CALL_START]" in msg.content:
                    m = re.search(r"\[TOOL_CALL_START\]\s*([^\s\n]+)\s*\n(\{.*?\})", msg.content, flags=re.DOTALL)
                    if m:
                        tc_name, tc_args = m.group(1), m.group(2)
                        tool_result = await mcp_client.call_tool(tc_name, tc_args)
                        messages.append({"role": "assistant", "content": msg.content})
                        messages.append({"role": "tool", "name": tc_name, "content": tool_result})
                        continue
                if msg.content:
                    text = re.sub(r"<think>.*?</think>\s*", "", msg.content, flags=re.DOTALL) if not enable_thinking else msg.content
                    if text:
                        yield text
                return

            messages.append(msg.model_dump(exclude_none=True))
            for tc in msg.tool_calls:
                tool_result = await mcp_client.call_tool(tc.function.name, tc.function.arguments)
                print(f"[MCP] {tc.function.name} -> {tool_result[:200]}", flush=True)
                messages.append(
                    {
                        "role": "tool",
                        "tool_call_id": tc.id,
                        "content": tool_result,
                    }
                )

    stream = await client.chat.completions.create(
        model=selected,
        messages=messages,
        temperature=req.temperature,
        extra_body=extra_body,
        stream=True,
    )

    in_think = False
    async for chunk in stream:
        delta = chunk.choices[0].delta.content
        if not delta:
            continue
        if not enable_thinking:
            if "<think>" in delta:
                in_think = True
                delta = delta.split("<think>", 1)[0]
            if in_think:
                if "</think>" in delta:
                    in_think = False
                    delta = delta.split("</think>", 1)[1].lstrip()
                else:
                    continue
        if delta:
            yield delta


@app.post("/chat/stream")
async def chat_stream(req: ChatRequest):
    return StreamingResponse(token_stream(req), media_type="text/plain; charset=utf-8")


async def voice_ndjson_stream(req: ChatRequest) -> AsyncGenerator[str, None]:
    """Стримит предложения и base64-чанки WAV по мере генерации LLM."""
    async for sentence in iter_sentences(token_stream(req)):
        for wav_bytes in tts_engine.stream_wav(sentence):
            payload = {
                "text": sentence,
                "audio_wav_b64": base64.b64encode(wav_bytes).decode("ascii"),
            }
            yield json.dumps(payload, ensure_ascii=False) + "\n"


@app.post("/chat/voice")
async def chat_voice(req: ChatRequest):
    return StreamingResponse(voice_ndjson_stream(req), media_type="application/x-ndjson")

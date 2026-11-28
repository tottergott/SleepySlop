"""TTS-прослойка (плейсхолдер + интеграция с VoiceAssistantRouter) и буфер предложений."""

import io
import re
import sys
import wave
from pathlib import Path
from typing import AsyncGenerator, Iterator

import numpy as np

SENTENCE_END_RE = re.compile(r"([.!?…\n]+(?:\s+|$))")


async def iter_sentences(tokens: AsyncGenerator[str, None]) -> AsyncGenerator[str, None]:
    """Буферизует токены LLM и отдает готовые предложения для мгновенного TTS."""
    buffer = ""
    async for token in tokens:
        buffer += token
        parts = SENTENCE_END_RE.split(buffer)
        if len(parts) > 1:
            # Склеиваем пары (текст + разделитель), оставляя хвост в буфере
            for i in range(0, len(parts) - 1, 2):
                sentence = (parts[i] + parts[i + 1]).strip()
                if sentence:
                    yield sentence
            buffer = parts[-1]
    if buffer.strip():
        yield buffer.strip()


def pcm_to_wav_bytes(audio: np.ndarray, sample_rate: int) -> bytes:
    """Конвертирует float32/int16 numpy-массив в WAV-байты."""
    if audio.dtype != np.int16:
        audio = np.clip(audio, -1.0, 1.0)
        audio = (audio * 32767).astype(np.int16)
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(audio.tobytes())
    return buf.getvalue()


class BaseTTS:
    def stream_wav(self, text: str) -> Iterator[bytes]:
        raise NotImplementedError


class PlaceholderTTS(BaseTTS):
    """Заглушка TTS: генерирует короткую тишину (WAV) и логирует текст."""

    def stream_wav(self, text: str) -> Iterator[bytes]:
        sr = 24000
        silence = np.zeros(int(sr * 0.1), dtype=np.int16)
        yield pcm_to_wav_bytes(silence, sr)


class VoiceCloningTTS(BaseTTS):
    """Обертка над VoiceAssistantRouter из проекта voice_cloning."""

    def __init__(self, repo_dir: str, voice: str = "glados", policy: str = "balanced"):
        path = Path(repo_dir)
        if not path.exists():
            raise FileNotFoundError(f"Папка voice_cloning не найдена: {repo_dir}")
        if str(path) not in sys.path:
            sys.path.insert(0, str(path))

        from voice_assistant_router import VoiceAssistantRouter  # type: ignore

        self.router = VoiceAssistantRouter(default_voice=voice, policy=policy)

    def stream_wav(self, text: str) -> Iterator[bytes]:
        for chunk, sr in self.router.stream(text):
            yield pcm_to_wav_bytes(chunk, sr)


def create_tts(backend: str, repo_dir: str, voice: str, policy: str) -> BaseTTS:
    if backend == "voice_cloning":
        return VoiceCloningTTS(repo_dir=repo_dir, voice=voice, policy=policy)
    return PlaceholderTTS()

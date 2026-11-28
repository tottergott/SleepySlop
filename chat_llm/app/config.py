import os
from pathlib import Path
import yaml
from dotenv import load_dotenv

ROOT_DIR = Path(__file__).resolve().parent.parent
load_dotenv(ROOT_DIR / ".env")


def load_models_config() -> dict:
    with open(ROOT_DIR / "config" / "models.yaml", "r", encoding="utf-8") as f:
        return yaml.safe_load(f)["models"]


LLM_BASE_URL = os.getenv("LLM_BASE_URL", "http://localhost:8000/v1")
DEFAULT_MODEL = os.getenv("ASSISTANT_MODEL", "qwen3-8b")
DEFAULT_THINKING = os.getenv("ENABLE_THINKING", "false").lower() in ("1", "true", "yes")

TTS_BACKEND = os.getenv("TTS_BACKEND", "placeholder")  # placeholder | voice_cloning
VOICE_CLONING_DIR = os.getenv("VOICE_CLONING_DIR", "/mnt/r/prog/SleepySlop/voice_cloning")
TTS_VOICE = os.getenv("TTS_VOICE", "glados")
TTS_POLICY = os.getenv("TTS_POLICY", "balanced")

#!/usr/bin/env python3
"""Скачивание GGUF-моделей с Hugging Face с использованием HF_TOKEN из .env."""

import argparse
import os
from pathlib import Path

import yaml
from dotenv import load_dotenv
from huggingface_hub import hf_hub_download

ROOT_DIR = Path(__file__).resolve().parent.parent
MODELS_DIR = ROOT_DIR / "models"
CONFIG_PATH = ROOT_DIR / "config" / "models.yaml"


def load_models_config() -> dict:
    with open(CONFIG_PATH, "r", encoding="utf-8") as f:
        return yaml.safe_load(f)["models"]


def download_model(key: str, cfg: dict, token: str | None) -> Path:
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    print(f"[+] Скачивание {key}: {cfg['repo_id']} / {cfg['filename']} ...")
    path = hf_hub_download(
        repo_id=cfg["repo_id"],
        filename=cfg["filename"],
        local_dir=str(MODELS_DIR),
        token=token,
    )
    print(f"[✓] Готово: {path}")
    return Path(path)


def main() -> None:
    load_dotenv(ROOT_DIR / ".env")
    token = os.getenv("HF_TOKEN")
    models_cfg = load_models_config()

    parser = argparse.ArgumentParser(description="Скачать GGUF модели для ассистента")
    parser.add_argument(
        "--model",
        choices=[*models_cfg.keys(), "all"],
        default="all",
        help="Какую модель скачать (по умолчанию: all)",
    )
    args = parser.parse_args()

    targets = list(models_cfg.keys()) if args.model == "all" else [args.model]
    for key in targets:
        download_model(key, models_cfg[key], token)


if __name__ == "__main__":
    main()

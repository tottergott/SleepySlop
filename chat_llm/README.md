# Voice Assistant Pipeline (WSL / Linux)

Базовый пайплайн для локального голосового ассистента под **RTX 3060 12 GB**:
- Модели: `qwen3-8b` (основная) и `qwen3-4b` (быстрая), конфигурация в `config/models.yaml`.
- Стриминг токенов и переключение модели через `ASSISTANT_MODEL` в `.env` или параметр `model` в запросе.
- Режим `/no_think` для Qwen3 включён по умолчанию, чтобы убрать задержку перед первым словом.

## 1. Установка в WSL

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
```

Убедитесь, что в `.env` указан `HF_TOKEN` (и при желании `ASSISTANT_MODEL=qwen3-8b` или `qwen3-4b`).

## 2. Скачивание моделей

```bash
# Скачать обе модели (Qwen3-8B и Qwen3-4B)
python3 scripts/download_models.py

# Или только одну
python3 scripts/download_models.py --model qwen3-8b
```

## 3. Запуск LLM-сервера (Docker CUDA `llama.cpp`)

```bash
chmod +x scripts/run_llm.sh
./scripts/run_llm.sh qwen3-8b
# или
./scripts/run_llm.sh qwen3-4b
```

## 4. Запуск бэкенда ассистента

В другом терминале WSL:
```bash
source .venv/bin/activate
uvicorn app.main:app --host 0.0.0.0 --port 8080
```

Проверка стриминга:
```bash
curl -N -X POST http://localhost:8080/chat/stream \
  -H "Content-Type: application/json" \
  -d '{"message": "Привет! Какая сегодня погода?", "model": "qwen3-8b"}'
```

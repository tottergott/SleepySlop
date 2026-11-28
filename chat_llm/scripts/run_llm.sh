#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

if [[ -f ".env" ]]; then
  set -a
  source ".env"
  set +a
fi

MODEL_KEY="${1:-${ASSISTANT_MODEL:-qwen3-8b}}"
HOST="${LLM_HOST:-0.0.0.0}"
PORT="${LLM_PORT:-8000}"

readarray -t MODEL_META < <(python3 -c "
import yaml, sys
with open('config/models.yaml', 'r', encoding='utf-8') as f:
    models = yaml.safe_load(f)['models']
key = sys.argv[1]
if key not in models:
    sys.exit(f'Неизвестная модель: {key}. Доступные: {list(models.keys())}')
m = models[key]
print(m['filename'])
print(m['ctx_size'])
print(m['gpu_layers'])
print(m.get('chat_template', ''))
" "$MODEL_KEY")

MODEL_FILE="models/${MODEL_META[0]}"
CTX_SIZE="${MODEL_META[1]}"
GPU_LAYERS="${MODEL_META[2]}"
CHAT_TEMPLATE="${MODEL_META[3]}"

if [[ ! -f "$MODEL_FILE" ]]; then
  echo "Файл модели не найден: $MODEL_FILE"
  echo "Сначала скачайте его: python3 scripts/download_models.py --model $MODEL_KEY"
  exit 1
fi

EXTRA_ARGS=()
if [[ -n "$CHAT_TEMPLATE" ]]; then
  EXTRA_ARGS+=(--chat-template-file "/config/${CHAT_TEMPLATE}")
fi

echo "Запуск llama-server (Docker CUDA) для модели: $MODEL_KEY ($MODEL_FILE)"
echo "Адрес: http://${HOST}:${PORT}/v1"

exec docker run --rm -it \
  --gpus all \
  -p "${PORT}:8000" \
  -v "${ROOT_DIR}/models:/models:ro" \
  -v "${ROOT_DIR}/config:/config:ro" \
  ghcr.io/ggml-org/llama.cpp:server-cuda \
  -m "/models/${MODEL_META[0]}" \
  --host 0.0.0.0 \
  --port 8000 \
  -c "$CTX_SIZE" \
  -ngl "$GPU_LAYERS" \
  --jinja \
  --flash-attn on \
  "${EXTRA_ARGS[@]}"

#!/usr/bin/env python3
"""QLoRA-дообучение YandexGPT-5-Lite-8B-instruct на вызов инструментов (MCP) под 12 GB VRAM."""

import argparse
import json
from pathlib import Path

from datasets import concatenate_datasets, load_dataset
from unsloth import FastLanguageModel
from trl import SFTConfig, SFTTrainer


def _parse_glaive_row(example: dict) -> dict:
    msgs = example["messages"]
    if isinstance(msgs, str):
        msgs = json.loads(msgs)
    funcs = example.get("functions")
    if isinstance(funcs, str) and funcs.strip():
        funcs = json.loads(funcs)
    else:
        funcs = None

    # Преобразуем function_call (glaive) в единый формат, совместимый с tool_calls / <tool_call>
    normalized = []
    for m in msgs:
        role = m.get("role", "user")
        content = m.get("content") or ""
        if role == "assistant" and m.get("function_call"):
            fc = m["function_call"]
            args = fc.get("arguments", {})
            if isinstance(args, str):
                try:
                    args = json.loads(args)
                except Exception:
                    pass
            content = f"<tool_call>\n{json.dumps({'name': fc.get('name', ''), 'arguments': args}, ensure_ascii=False)}\n</tool_call>"
        elif role == "function":
            role = "tool"
        normalized.append({"role": role, "content": content})

    if funcs:
        tools_desc = json.dumps(funcs, ensure_ascii=False)
        if normalized and normalized[0]["role"] == "system":
            normalized[0]["content"] += f"\n\nДоступные функции:\n{tools_desc}"
        else:
            normalized.insert(0, {"role": "system", "content": f"Доступные функции:\n{tools_desc}"})

    return {"messages": normalized}


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default="yandex/YandexGPT-5-Lite-8B-instruct")
    parser.add_argument("--hf-dataset", default="korotkov/glaive-function-calling-v2-ru-parsed")
    parser.add_argument("--max-samples", type=int, default=1500)
    parser.add_argument("--local-dataset", default="training/sample_dataset.jsonl")
    parser.add_argument("--output-dir", default="/big/ai_training/outputs/yandexgpt-tools-lora")
    parser.add_argument("--epochs", type=int, default=1)
    parser.add_argument("--max-seq-len", type=int, default=2048)
    args = parser.parse_args()

    model, tokenizer = FastLanguageModel.from_pretrained(
        model_name=args.model,
        max_seq_length=args.max_seq_len,
        dtype=None,
        load_in_4bit=True,
    )

    model = FastLanguageModel.get_peft_model(
        model,
        r=16,
        target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"],
        lora_alpha=16,
        lora_dropout=0,
        bias="none",
        use_gradient_checkpointing="unsloth",
    )

    ds_hf = load_dataset(args.hf_dataset, split=f"train[:{args.max_samples}]")
    ds_hf = ds_hf.map(_parse_glaive_row, remove_columns=ds_hf.column_names)

    datasets_list = [ds_hf]
    if args.local_dataset and Path(args.local_dataset).exists():
        ds_local = load_dataset("json", data_files=args.local_dataset, split="train")
        datasets_list.extend([ds_local] * 10)  # усиливаем наши MCP-примеры

    dataset = concatenate_datasets(datasets_list).shuffle(seed=42)

    def format_row(example: dict) -> dict:
        text = tokenizer.apply_chat_template(
            example["messages"],
            tokenize=False,
            add_generation_prompt=False,
        )
        return {"text": text}

    dataset = dataset.map(format_row, remove_columns=dataset.column_names)

    trainer = SFTTrainer(
        model=model,
        tokenizer=tokenizer,
        train_dataset=dataset,
        dataset_text_field="text",
        max_seq_length=args.max_seq_len,
        args=SFTConfig(
            output_dir=args.output_dir,
            per_device_train_batch_size=1,
            gradient_accumulation_steps=8,
            warmup_steps=10,
            num_train_epochs=args.epochs,
            learning_rate=2e-4,
            fp16=True,
            logging_steps=10,
            save_strategy="epoch",
            optim="adamw_8bit",
        ),
    )

    trainer.train()
    gguf_dir = args.output_dir + "-gguf"
    model.save_pretrained_gguf(
        gguf_dir,
        tokenizer,
        quantization_method="q4_k_m",
    )
    print(f"Готово! GGUF сохранён в {gguf_dir}")


if __name__ == "__main__":
    main()

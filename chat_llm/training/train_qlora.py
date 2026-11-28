#!/usr/bin/env python3
"""QLoRA-дообучение YandexGPT-5-Lite-8B-instruct на вызов инструментов (MCP) под 12 GB VRAM."""

import argparse
from datasets import load_dataset
from unsloth import FastLanguageModel
from trl import SFTConfig, SFTTrainer


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default="yandex/YandexGPT-5-Lite-8B-instruct")
    parser.add_argument("--dataset", default="training/sample_dataset.jsonl")
    parser.add_argument("--output-dir", default="training/outputs/yandexgpt-tools-lora")
    parser.add_argument("--epochs", type=int, default=2)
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

    dataset = load_dataset("json", data_files=args.dataset, split="train")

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
    model.save_pretrained_gguf(
        args.output_dir + "-gguf",
        tokenizer,
        quantization_method="q4_k_m",
    )


if __name__ == "__main__":
    main()

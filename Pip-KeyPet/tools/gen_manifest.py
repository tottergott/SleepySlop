#!/usr/bin/env python3
"""Packages ESP-IDF build binaries into web-flasher/ and generates ESP Web Tools manifest.json + build-info.json.

Usage:
    python3 tools/gen_manifest.py <esp_idf_build_dir> <web_flasher_dir>
"""
import datetime
import json
import os
import re
import shutil
import subprocess
import sys

CANONICAL_NAMES = {
    0x0: "bootloader.bin",
    0x8000: "partitions.bin",
    0xF000: "boot_app0.bin",
    0x20000: "firmware.bin",
}


def read_project_version(repo_root: str) -> str:
    cmake_path = os.path.join(repo_root, "firmware", "CMakeLists.txt")
    if os.path.exists(cmake_path):
        m = re.search(r'PROJECT_VER\s+"([^"]+)"', open(cmake_path, encoding="utf-8").read())
        if m:
            return m.group(1)
    return "2.0.0"


def read_git_sha(repo_root: str) -> str:
    try:
        return subprocess.check_output(
            ["git", "-C", repo_root, "rev-parse", "--short", "HEAD"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
    except Exception:
        return "local"


def parse_flash_parts(build_dir: str) -> list[tuple[int, str]]:
    flasher_json = os.path.join(build_dir, "flasher_args.json")
    if os.path.exists(flasher_json):
        data = json.load(open(flasher_json, encoding="utf-8"))
        flash_files = data.get("flash_files", {})
        parts = [(int(addr, 16), rel) for addr, rel in flash_files.items()]
        return sorted(parts, key=lambda x: x[0])

    flash_args = os.path.join(build_dir, "flash_args")
    if os.path.exists(flash_args):
        tokens = open(flash_args, encoding="utf-8").read().split()
        parts = []
        for i in range(0, len(tokens) - 1):
            if tokens[i].startswith("0x") and not tokens[i + 1].startswith("-"):
                parts.append((int(tokens[i], 16), tokens[i + 1]))
        return sorted(parts, key=lambda x: x[0])

    raise FileNotFoundError(f"Neither flasher_args.json nor flash_args found in {build_dir}")


def main() -> int:
    if len(sys.argv) != 3:
        print("Usage: gen_manifest.py <esp_idf_build_dir> <web_flasher_dir>", file=sys.stderr)
        return 2

    build_dir = os.path.abspath(sys.argv[1])
    web_dir = os.path.abspath(sys.argv[2])
    repo_root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    fw_out_dir = os.path.join(web_dir, "firmware")
    os.makedirs(fw_out_dir, exist_ok=True)

    raw_parts = parse_flash_parts(build_dir)
    if not raw_parts:
        raise RuntimeError(f"No flash parts parsed from {build_dir}")

    manifest_parts = []
    info_parts = []
    total_bytes = 0

    for offset, rel_path in raw_parts:
        src = os.path.join(build_dir, rel_path)
        if not os.path.exists(src):
            raise FileNotFoundError(f"Missing binary referenced by build: {src}")

        out_name = CANONICAL_NAMES.get(offset, os.path.basename(rel_path))
        dst = os.path.join(fw_out_dir, out_name)
        shutil.copy2(src, dst)
        size = os.path.getsize(dst)
        total_bytes += size

        manifest_parts.append({"path": f"firmware/{out_name}", "offset": offset})
        info_parts.append({
            "name": out_name,
            "path": f"firmware/{out_name}",
            "offset": offset,
            "offset_hex": hex(offset),
            "size_bytes": size,
        })

    version = read_project_version(repo_root)
    manifest = {
        "name": "Пипа — KeyPet (Starboy Edition)",
        "version": version,
        "new_install_prompt_erase": False,
        "builds": [
            {
                "chipFamily": "ESP32-S3",
                "parts": manifest_parts,
            }
        ],
    }

    build_info = {
        "name": "Пипа — KeyPet (Starboy Edition)",
        "version": version,
        "chip": "ESP32-S3",
        "built_at": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "commit": read_git_sha(repo_root),
        "total_bytes": total_bytes,
        "parts": info_parts,
    }

    with open(os.path.join(web_dir, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
        f.write("\n")

    with open(os.path.join(web_dir, "build-info.json"), "w", encoding="utf-8") as f:
        json.dump(build_info, f, ensure_ascii=False, indent=2)
        f.write("\n")

    print(f"Generated {web_dir}/manifest.json (v{version}, {len(manifest_parts)} parts, {total_bytes // 1024} KB)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

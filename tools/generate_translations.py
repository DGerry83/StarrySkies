#!/usr/bin/env python3
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DESIGN = ROOT / ".flybywire/active/2026-12-26_DesignSpec_StarrySkies/DESIGN_SPEC.md"
OUTPUT = ROOT / "assets/translations/StarrySkies_en.txt"
EXPECTED_COUNT = 171


def approved_strings():
    text = DESIGN.read_text(encoding="utf-8")
    section = text.split("## 7. Content & Strings", 1)[1].split("## 8.", 1)[0]
    values = {}
    duplicate_ids = []
    for line in section.splitlines():
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        if len(cells) >= 3:
            key, value = cells[1].strip("`"), cells[2].strip()
        elif len(cells) == 2 and "`:" in cells[1]:
            key, value = cells[1].split("`:", 1)
            key, value = key.strip("`"), value.strip()
        else:
            continue
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_.]*", key):
            continue
        if key in values:
            if values[key] != value:
                raise ValueError(f"Conflicting values for {key}")
            duplicate_ids.append(key)
        values[key] = value
    if duplicate_ids:
        print(f"duplicate_ids: {duplicate_ids}")
    if len(values) != EXPECTED_COUNT:
        raise ValueError(f"Expected {EXPECTED_COUNT} unique string IDs, found {len(values)}")
    if any(not value for value in values.values()):
        raise ValueError("Empty translation value")
    return values


def validate(path, expected):
    raw = path.read_bytes()
    if not raw.startswith(b"\xff\xfe"):
        raise ValueError("Missing UTF-16LE BOM")
    lines = raw[2:].decode("utf-16-le").splitlines()
    if len(lines) != EXPECTED_COUNT:
        raise ValueError(f"Expected {EXPECTED_COUNT} lines, found {len(lines)}")
    for line, (key, value) in zip(lines, expected.items()):
        if line != f"${key}\t{value}":
            raise ValueError(f"Translation mismatch at {key}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    expected = approved_strings()
    if not args.check:
        OUTPUT.parent.mkdir(parents=True, exist_ok=True)
        text = "\n".join(f"${key}\t{value}" for key, value in expected.items()) + "\n"
        OUTPUT.write_bytes(b"\xff\xfe" + text.encode("utf-16-le"))
    validate(OUTPUT, expected)
    print(f"status: PASS; strings: {EXPECTED_COUNT}; path: {OUTPUT}")


if __name__ == "__main__":
    main()

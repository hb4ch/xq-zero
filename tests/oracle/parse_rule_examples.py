#!/usr/bin/env python3
"""Extract the worked cycle examples from the pinned Pikafish rules snapshot."""

import hashlib
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
HTML_PATH = ROOT / "docs/rules/pikafish-2023-11-22.html"
OUT_PATH = ROOT / "tests/rules_vectors/pikafish_2023_11_22.txt"


def main() -> int:
    text = HTML_PATH.read_text(encoding="utf-8")
    sections = re.finditer(
        r'<h4[^>]*id="例(\d+)"[^>]*>.*?</h4>(.*?)(?=<h4|$)', text, re.S
    )
    rows = []
    for match in sections:
        number = int(match.group(1))
        body = match.group(2)
        fen_line = re.search(r"<li>([^<]*?)\s+([wb])\s+moves\s+([^<]+)</li>", body)
        expected = re.search(r"<li><code>(.*?)</code></li>", body, re.S)
        if not fen_line or not expected:
            print(f"could not parse example {number}", file=sys.stderr)
            return 1
        placement, side, move_text = fen_line.groups()
        expected_text = expected.group(1).strip()
        if "判和" in expected_text:
            winner, reason = "draw", "repetition_draw"
        elif "红方被判负" in expected_text:
            if "红方长将" in expected_text:
                reason = "repetition_perpetual_check"
            elif "红方长捉" in expected_text:
                reason = "repetition_perpetual_chase"
            else:
                print(f"unknown reason in example {number}: {expected_text}", file=sys.stderr)
                return 1
            winner = "black"
        elif "黑方被判负" in expected_text:
            if "黑方长将" in expected_text:
                reason = "repetition_perpetual_check"
            elif "黑方长捉" in expected_text:
                reason = "repetition_perpetual_chase"
            else:
                print(f"unknown reason in example {number}: {expected_text}", file=sys.stderr)
                return 1
            winner = "red"
        else:
            print(f"unknown result in example {number}: {expected_text}", file=sys.stderr)
            return 1
        fen = f"{placement} {side} - - 0 1"
        rows.append((number, fen, move_text.strip(), winner, reason, expected_text))

    digest = hashlib.sha256(text.encode("utf-8")).hexdigest()
    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "# Pikafish Chinese Xiangqi Program Competition Rules (revision 2023-11-22)",
        "# Source: https://www.pikafish.com/rule.html",
        f"# Snapshot: docs/rules/pikafish-2023-11-22.html sha256={digest}",
        "# Format: id<TAB>FEN<TAB>ICCS moves<TAB>expected winner<TAB>expected reason",
        "# FEN is padded to six fields with rule60=0, fullmove=1.",
        f"# Parsed {len(rows)} examples.",
    ]
    for number, fen, moves, winner, reason, expected_text in rows:
        lines.append(f"# 例{number}: {expected_text}")
        lines.append(f"例{number}\t{fen}\t{moves}\t{winner}\t{reason}")
    OUT_PATH.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {len(rows)} vectors to {OUT_PATH}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

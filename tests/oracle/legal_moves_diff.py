#!/usr/bin/env python3
"""Differential test of xqcore's move generator against pyffish.

pyffish is only a development-time oracle (GPL code stays outside the
product tree). It uses 1-based ranks; xqcore uses ICCS with 0-based ranks.

Usage:
  .venv/bin/python tests/oracle/legal_moves_diff.py --build build
"""

import argparse
import random
import subprocess
import sys


def ff_move_to_iccs(text: str) -> str:
    """Convert a pyffish move like 'a1a2' or 'h10g8' to ICCS 'a0a1'."""

    def read_position(i: int):
        file_char = text[i]
        i += 1
        digits = ""
        while i < len(text) and text[i].isdigit():
            digits += text[i]
            i += 1
        if not digits:
            raise ValueError(f"bad pyffish move: {text}")
        return file_char, int(digits) - 1, i

    f1, r1, i = read_position(0)
    f2, r2, i = read_position(i)
    if i != len(text):
        raise ValueError(f"bad pyffish move: {text}")
    return f"{f1}{r1}{f2}{r2}"


def py_perft(pyffish, fen: str, depth: int) -> int:
    if depth <= 0:
        return 1
    legal = pyffish.legal_moves("xiangqi", fen, [])
    if depth == 1:
        return len(legal)
    total = 0
    for move in legal:
        next_fen = pyffish.get_fen("xiangqi", fen, [move])
        total += py_perft(pyffish, next_fen, depth - 1)
    return total


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build", help="directory with xq-moves/xq-perft")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--games", type=int, default=40)
    parser.add_argument("--plies", type=int, default=40)
    parser.add_argument("--max-positions", type=int, default=2000)
    parser.add_argument("--perft-samples", type=int, default=10)
    parser.add_argument("--perft-depth", type=int, default=2)
    args = parser.parse_args()

    try:
        import pyffish
    except ImportError:
        print("pyffish is not installed; see tests/oracle/README.md", file=sys.stderr)
        return 2

    rng = random.Random(args.seed)
    start = pyffish.start_fen("xiangqi")
    fens = []
    for _ in range(args.games):
        fen = start
        for _ in range(args.plies):
            fens.append(fen)
            if len(fens) >= args.max_positions:
                break
            legal = pyffish.legal_moves("xiangqi", fen, [])
            if not legal:
                break
            move = rng.choice(legal)
            fen = pyffish.get_fen("xiangqi", fen, [move])
        if len(fens) >= args.max_positions:
            break

    proc = subprocess.run(
        [f"{args.build}/xq-moves"],
        input="\n".join(fens) + "\n",
        capture_output=True,
        text=True,
        check=True,
    )
    lines = proc.stdout.splitlines()
    if len(lines) != len(fens):
        print(f"xq-moves returned {len(lines)} lines for {len(fens)} positions", file=sys.stderr)
        return 1

    mismatches = 0
    for fen, line in zip(fens, lines):
        legal = pyffish.legal_moves("xiangqi", fen, [])
        expected = sorted(ff_move_to_iccs(move) for move in legal)
        actual = sorted(line.split())
        if expected != actual:
            mismatches += 1
            if mismatches <= 5:
                print("MISMATCH:", fen)
                print("  only pyffish:", sorted(set(expected) - set(actual)))
                print("  only xqcore: ", sorted(set(actual) - set(expected)))
                print("  counts:", len(expected), len(actual))
    print(f"checked {len(fens)} positions for legal moves; mismatches: {mismatches}")

    perft_mismatches = 0
    samples = rng.sample(fens, min(args.perft_samples, len(fens)))
    for fen in samples:
        expected = py_perft(pyffish, fen, args.perft_depth)
        proc = subprocess.run(
            [f"{args.build}/xq-perft", "-d", str(args.perft_depth), fen],
            capture_output=True,
            text=True,
            check=True,
        )
        actual = int(proc.stdout.strip())
        if expected != actual:
            perft_mismatches += 1
            print(f"PERFT MISMATCH depth={args.perft_depth}: {fen}")
            print("  pyffish:", expected, "xqcore:", actual)
    print(
        f"checked {len(samples)} perft samples at depth {args.perft_depth}; "
        f"mismatches: {perft_mismatches}"
    )
    return 1 if (mismatches or perft_mismatches) else 0


if __name__ == "__main__":
    sys.exit(main())

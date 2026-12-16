#!/usr/bin/env python3
"""Smoke-test xq-arena with Pikafish and replay every PGN with xq-referee."""

import argparse
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import arena_tests as at  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build")
    parser.add_argument("--engine", default="")
    parser.add_argument("--games", type=int, default=2)
    parser.add_argument("--movetime", type=int, default=20)
    parser.add_argument("--grace", type=int, default=1000)
    parser.add_argument("--concurrency", type=int, default=2)
    args = parser.parse_args()

    build = pathlib.Path(args.build).resolve()
    if args.engine:
        engine = pathlib.Path(args.engine).resolve()
    else:
        engine = (
            pathlib.Path(__file__).resolve().parents[2]
            / "third_party/pikafish/Pikafish-Linux-x86-64-universal"
        )
    if not engine.exists():
        print(f"SKIP: Pikafish engine not found at {engine}")
        return 77

    arena = build / "xq-arena"
    referee = build / "xq-referee"
    for path in (arena, referee, engine):
        if not path.exists():
            print(f"missing required file: {path}", file=sys.stderr)
            return 1
    if " " in str(engine):
        print("SKIP: engine path contains spaces; the arena command syntax does not support it")
        return 77

    with tempfile.TemporaryDirectory(prefix="arena_pikafish_", dir=str(build)) as tmp:
        pgn = pathlib.Path(tmp) / "pikafish.pgn"
        command = [
            str(arena),
            "--engine",
            f"A={engine}",
            "--engine",
            f"B={engine}",
            "--games",
            str(args.games),
            "--concurrency",
            str(args.concurrency),
            "--movetime",
            str(args.movetime),
            "--grace",
            str(args.grace),
            "--option",
            "A:Threads=1",
            "--option",
            "A:Hash=32",
            "--option",
            "B:Threads=1",
            "--option",
            "B:Hash=32",
            "--seed",
            "42",
            "--pgn",
            str(pgn),
        ]
        proc = subprocess.run(command, capture_output=True, text=True, timeout=180)
        if proc.returncode != 0:
            print(proc.stdout, file=sys.stderr)
            print(proc.stderr, file=sys.stderr)
            return 1
        print(proc.stdout.strip())
        games = at.parse_games(pgn.read_text(encoding="utf-8"))
        if len(games) != args.games:
            print(f"expected {args.games} PGN games, got {len(games)}", file=sys.stderr)
            return 1
        for index, game in enumerate(games, start=1):
            at.verify_pgn_game(game, referee)
            reason = game["tags"].get("Reason")
            if reason in at.ADMIN_REASONS:
                print(
                    f"Pikafish game {index} ended administratively: {reason}",
                    file=sys.stderr,
                )
                return 1
            print(
                f"verified Pikafish game {index}: result={game['tags'].get('Result')} "
                f"reason={reason} plies={len(game['moves'])}"
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())

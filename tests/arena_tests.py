#!/usr/bin/env python3
"""Integration tests for xq-arena using the scripted fake UCI engine."""

import argparse
import pathlib
import re
import subprocess
import sys
import tempfile


RESULT_WINNER = {"1-0": "red", "0-1": "black", "1/2-1/2": "draw"}
ADMIN_REASONS = {"timeout", "illegal_move", "engine_crash", "resign", "max_plies"}

MATE_FEN = "4k4/R8/2N3N2/9/9/9/9/9/9/3K5 w - - 0 1"
REPETITION_FEN = "3k4r/9/9/9/9/9/9/9/9/R3K4 w - - 0 1"
LIMIT_FEN = "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 119 60"


def parse_games(text: str):
    text = text.strip()
    if not text:
        return []
    chunks = re.split(r"\n[ \t]*\n(?=[ \t]*\[)", text)
    games = []
    for chunk in chunks:
        tags = {}
        for match in re.finditer(
            r'^\[([^\s\]"]+)\s+"((?:[^"\\]|\\.)*)"\]\s*$', chunk, re.M
        ):
            tags[match.group(1)] = re.sub(r"\\(.)", r"\1", match.group(2))
        blank = re.search(r"\n[ \t]*\n", chunk)
        movetext = chunk[blank.end() :] if blank else ""
        tokens = movetext.split()
        moves = [t for t in tokens if re.fullmatch(r"[a-i][0-9][a-i][0-9]", t)]
        result_tokens = [
            t for t in tokens if t in ("1-0", "0-1", "1/2-1/2", "*")
        ]
        games.append(
            {
                "tags": tags,
                "moves": moves,
                "movetext_result": result_tokens[-1] if result_tokens else None,
            }
        )
    return games


def parse_referee_output(text: str):
    values = {}
    for token in text.split():
        if "=" in token:
            key, value = token.split("=", 1)
            values[key] = value
    return values


def replay_game(referee: pathlib.Path, tags, moves):
    proc = subprocess.run(
        [str(referee), tags["FEN"], *moves],
        capture_output=True,
        text=True,
        timeout=30,
    )
    if proc.returncode != 0:
        raise AssertionError(
            f"xq-referee failed on {tags['FEN']} {' '.join(moves)}: {proc.stderr}"
        )
    return parse_referee_output(proc.stdout.strip())


def verify_pgn_game(game, referee: pathlib.Path):
    tags = game["tags"]
    if tags.get("Result") != game["movetext_result"]:
        raise AssertionError(
            f"PGN Result tag {tags.get('Result')!r} != movetext "
            f"{game['movetext_result']!r}"
        )
    replay = replay_game(referee, tags, game["moves"])
    reason = tags.get("Reason")
    if reason not in ADMIN_REASONS:
        expected_winner = RESULT_WINNER[tags["Result"]]
        if replay.get("winner") != expected_winner:
            raise AssertionError(
                f"replay winner {replay.get('winner')!r}, expected {expected_winner!r}"
            )
        if replay.get("reason") != reason:
            raise AssertionError(
                f"replay reason {replay.get('reason')!r}, expected {reason!r}"
            )
    return replay


def write_moves(directory: pathlib.Path, name: str, moves):
    path = directory / name
    path.write_text("".join(move + "\n" for move in moves), encoding="utf-8")
    if " " in str(path):
        raise AssertionError(f"temporary path contains a space: {path}")
    return path


def engine_arg(label: str, fake: pathlib.Path, script=None, extra=()):
    parts = [f"{label}={fake}", "--name", f"Fake{label}"]
    if script is not None:
        parts += ["--moves", str(script)]
    parts += list(extra)
    return " ".join(parts)


def run_arena(arena: pathlib.Path, args, expect_returncode=0, timeout=60):
    proc = subprocess.run(
        [str(arena), *args], capture_output=True, text=True, timeout=timeout
    )
    if proc.returncode != expect_returncode:
        raise AssertionError(
            f"xq-arena exited {proc.returncode} (expected {expect_returncode})\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def case_dir(root: pathlib.Path, name: str):
    directory = root / name
    directory.mkdir(parents=True, exist_ok=True)
    return directory


def test_checkmate(arena, referee, fake, root):
    directory = case_dir(root, "checkmate")
    red = write_moves(directory, "fake_red.txt", ["a8e8"])
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    proc = run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--start-fen",
            MATE_FEN,
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--seed",
            "7",
            "--pgn",
            str(pgn),
        ],
    )
    if "A wins: 1" not in proc.stdout:
        raise AssertionError(proc.stdout)
    games = parse_games(pgn.read_text(encoding="utf-8"))
    if len(games) != 1:
        raise AssertionError(f"expected 1 game, got {len(games)}")
    game = games[0]
    tags = game["tags"]
    if game["moves"] != ["a8e8"]:
        raise AssertionError(f"unexpected moves: {game['moves']}")
    expected_tags = {
        "Result": "1-0",
        "Reason": "checkmate",
        "Termination": "normal",
        "White": "A",
        "Black": "B",
        "EngineWhite": "FakeA",
        "EngineBlack": "FakeB",
        "RuleSet": "pikafish-2023-11-22",
        "Seed": "7",
    }
    for key, value in expected_tags.items():
        if tags.get(key) != value:
            raise AssertionError(f"tag {key}={tags.get(key)!r}, expected {value!r}")
    verify_pgn_game(game, referee)


def test_repetition_draw(arena, referee, fake, root):
    directory = case_dir(root, "repetition")
    red = write_moves(directory, "fake_red.txt", ["a0a1", "a1a0", "a0a1", "a1a0"])
    black = write_moves(directory, "fake_black.txt", ["i9i8", "i8i9", "i9i8", "i8i9"])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--start-fen",
            REPETITION_FEN,
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    if len(games) != 1:
        raise AssertionError(f"expected 1 game, got {len(games)}")
    game = games[0]
    tags = game["tags"]
    if game["moves"] != ["a0a1", "i9i8", "a1a0", "i8i9",
                         "a0a1", "i9i8", "a1a0", "i8i9"]:
        raise AssertionError(f"unexpected moves: {game['moves']}")
    if tags.get("Result") != "1/2-1/2" or tags.get("Reason") != "repetition_draw":
        raise AssertionError(tags)
    verify_pgn_game(game, referee)


def test_natural_limit(arena, referee, fake, root):
    directory = case_dir(root, "natural_limit")
    red = write_moves(directory, "fake_red.txt", ["b0c2"])
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--start-fen",
            LIMIT_FEN,
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    if len(games) != 1:
        raise AssertionError(f"expected 1 game, got {len(games)}")
    game = games[0]
    tags = game["tags"]
    if game["moves"] != ["b0c2"]:
        raise AssertionError(f"unexpected moves: {game['moves']}")
    if tags.get("Result") != "1/2-1/2" or tags.get("Reason") != "natural_limit":
        raise AssertionError(tags)
    verify_pgn_game(game, referee)


def test_illegal_move(arena, referee, fake, root):
    directory = case_dir(root, "illegal_move")
    red = write_moves(directory, "fake_red.txt", ["a0a9"])
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    game = games[0]
    tags = game["tags"]
    if game["moves"] != []:
        raise AssertionError(f"illegal move should not be recorded: {game['moves']}")
    expected = {
        "Result": "0-1",
        "Reason": "illegal_move",
        "Termination": "rules infraction",
        "Offender": "red",
    }
    for key, value in expected.items():
        if tags.get(key) != value:
            raise AssertionError(f"tag {key}={tags.get(key)!r}, expected {value!r}")
    verify_pgn_game(game, referee)


def test_garbage_bestmove(arena, referee, fake, root):
    directory = case_dir(root, "garbage")
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, None, ["--garbage-on-go", "1"]),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    tags = games[0]["tags"]
    if tags.get("Result") != "0-1" or tags.get("Reason") != "illegal_move":
        raise AssertionError(tags)
    verify_pgn_game(games[0], referee)


def test_engine_crash(arena, referee, fake, root):
    directory = case_dir(root, "crash")
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, None, ["--crash-on-go", "1"]),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    tags = games[0]["tags"]
    expected = {
        "Result": "0-1",
        "Reason": "engine_crash",
        "Termination": "abandoned",
        "Offender": "red",
    }
    for key, value in expected.items():
        if tags.get(key) != value:
            raise AssertionError(f"tag {key}={tags.get(key)!r}, expected {value!r}")
    verify_pgn_game(games[0], referee)


def test_clock_timeout(arena, referee, fake, root):
    directory = case_dir(root, "timeout")
    red = write_moves(directory, "fake_red.txt", ["b0c2"])
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red, ["--delay-ms", "350"]),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--tc",
            "0.15+0",
            "--grace",
            "50",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    tags = games[0]["tags"]
    expected = {
        "Result": "0-1",
        "Reason": "timeout",
        "Termination": "time forfeit",
        "Offender": "red",
    }
    for key, value in expected.items():
        if tags.get(key) != value:
            raise AssertionError(f"tag {key}={tags.get(key)!r}, expected {value!r}")
    verify_pgn_game(games[0], referee)


def test_hanging_engine(arena, referee, fake, root):
    directory = case_dir(root, "hang")
    black = write_moves(directory, "fake_black.txt", [])
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, None, ["--hang-on-go", "1"]),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--movetime",
            "50",
            "--grace",
            "50",
            "--pgn",
            str(pgn),
        ],
        timeout=30,
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    tags = games[0]["tags"]
    if tags.get("Result") != "0-1" or tags.get("Reason") != "timeout":
        raise AssertionError(tags)
    if tags.get("Termination") != "time forfeit":
        raise AssertionError(tags)
    verify_pgn_game(games[0], referee)


def test_openings_and_illegal(arena, referee, fake, root):
    directory = case_dir(root, "openings")
    red = write_moves(directory, "fake_red.txt", ["a0a9"])
    black = write_moves(directory, "fake_black.txt", [])
    openings = directory / "openings.txt"
    openings.write_text("b0c2 h9g7\n", encoding="utf-8")
    pgn = directory / "game.pgn"
    run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--openings",
            str(openings),
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    games = parse_games(pgn.read_text(encoding="utf-8"))
    game = games[0]
    tags = game["tags"]
    if game["moves"] != ["b0c2", "h9g7"]:
        raise AssertionError(f"opening moves missing from PGN: {game['moves']}")
    if tags.get("Result") != "0-1" or tags.get("Reason") != "illegal_move":
        raise AssertionError(tags)
    verify_pgn_game(game, referee)


def test_concurrent_games(arena, referee, fake, root):
    directory = case_dir(root, "concurrency")
    red = write_moves(directory, "fake_red.txt", ["a0a1", "a1a0", "a0a1", "a1a0"])
    black = write_moves(directory, "fake_black.txt", ["i9i8", "i8i9", "i9i8", "i8i9"])
    pgn = directory / "game.pgn"
    proc = run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "4",
            "--concurrency",
            "2",
            "--no-color-swap",
            "--start-fen",
            REPETITION_FEN,
            "--tc",
            "5+0.1",
            "--grace",
            "100",
            "--pgn",
            str(pgn),
        ],
    )
    if "draws: 4" not in proc.stdout:
        raise AssertionError(proc.stdout)
    games = parse_games(pgn.read_text(encoding="utf-8"))
    if len(games) != 4:
        raise AssertionError(f"expected 4 games, got {len(games)}")
    for game in games:
        if game["tags"].get("Reason") != "repetition_draw":
            raise AssertionError(game["tags"])
        verify_pgn_game(game, referee)


def test_bad_opening_rejected(arena, referee, fake, root):
    directory = case_dir(root, "bad_opening")
    red = write_moves(directory, "fake_red.txt", [])
    black = write_moves(directory, "fake_black.txt", [])
    openings = directory / "openings.txt"
    openings.write_text("b0c2 a0a9\n", encoding="utf-8")
    proc = run_arena(
        arena,
        [
            "--engine",
            engine_arg("A", fake, red),
            "--engine",
            engine_arg("B", fake, black),
            "--games",
            "1",
            "--openings",
            str(openings),
            "--pgn",
            str(directory / "game.pgn"),
        ],
        expect_returncode=2,
    )
    if "illegal opening move" not in proc.stderr:
        raise AssertionError(proc.stderr)


TESTS = [
    ("checkmate", test_checkmate),
    ("repetition_draw", test_repetition_draw),
    ("natural_limit", test_natural_limit),
    ("illegal_move", test_illegal_move),
    ("garbage_bestmove", test_garbage_bestmove),
    ("engine_crash", test_engine_crash),
    ("clock_timeout", test_clock_timeout),
    ("hanging_engine", test_hanging_engine),
    ("openings", test_openings_and_illegal),
    ("concurrent_games", test_concurrent_games),
    ("bad_opening_rejected", test_bad_opening_rejected),
]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build")
    args = parser.parse_args()
    build = pathlib.Path(args.build).resolve()
    arena = build / "xq-arena"
    referee = build / "xq-referee"
    fake = build / "tests" / "uci_fake"
    for path in (arena, referee, fake):
        if not path.exists():
            print(f"missing test binary: {path}", file=sys.stderr)
            return 1

    failures = []
    with tempfile.TemporaryDirectory(prefix="arena_test_", dir=str(build)) as tmp:
        root = pathlib.Path(tmp)
        for name, test in TESTS:
            try:
                test(arena, referee, fake, root)
                print(f"PASS {name}")
            except Exception as exc:  # noqa: BLE001 - report every failing case
                failures.append(name)
                print(f"FAIL {name}: {exc}", file=sys.stderr)

    if failures:
        print(f"failed: {', '.join(failures)}", file=sys.stderr)
        return 1
    print(f"all {len(TESTS)} arena tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

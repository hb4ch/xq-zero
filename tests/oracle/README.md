# Development-time oracles

These scripts compare `xqcore` against independent implementations. They are
development tools only; GPL-licensed oracle code is not part of the product
tree.

## pyffish (Fairy-Stockfish)

Install and run from the repository root:

```sh
python3 -m venv .venv
.venv/bin/pip install pyffish
.venv/bin/python tests/oracle/legal_moves_diff.py --build build
```

The script generated random legal positions with pyffish and compares the
legal-move sets (converted from 1-based to ICCS 0-based ranks) and shallow
perft counts with `xq-moves` / `xq-perft`.

Note: pyffish's rule handling for repetition and long-check/chase differs from
the Pikafish computer rules; a difference there is not automatically an
`xqcore` bug. The authoritative rule vectors are transcribed from the
Pikafish rules and are tested by `xqcore` itself (M2).

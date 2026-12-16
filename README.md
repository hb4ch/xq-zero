# xq-zero

用现代硬件与基础设施复现 AlphaZero 在中国象棋上的核心思想：自对弈、MCTS 与策略/价值网络。

当前重点先把最基础的**规则裁判与对局基础设施**做正确，再往上接训练。

设计文档：[DESIGN.md](DESIGN.md)

## 规则集

采用 Pikafish 社区《中国象棋程序竞赛规则》（修订日期 2023-11-22）。

- 规则页快照：`docs/rules/pikafish-2023-11-22.html`
- 循环棋例测试向量：`tests/rules_vectors/pikafish_2023_11_22.txt`（39 条，由快照自动生成）
- 规则快照生成脚本：`tests/oracle/parse_rule_examples.py`

规则集标识固定为 `pikafish-2023-11-22`，后续如改变判罚需使用新标识。

## 当前进度

- [x] M1 规则内核：棋盘、着法生成、FEN/ICCS、make/unmake、perft
- [x] M2 判罚：困毙、将死、自然限着、三循环/长将/长捉、子力不足；规则页 39 个棋例全部通过
- [ ] M3 `Game`、PGN、轨迹格式、回放校验器
- [ ] M4 `xq-arena`：UCI 对局、时钟、并发、开局、统计
- [ ] M5 `xq-selfplay` 骨架

## 构建与测试

需要 C++20 编译器与 CMake。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

当前常用工具：

```sh
./build/xq-perft -d 5                                   # 起始局面 perft
./build/xq-perft -d 4 --divide "FEN"                    # 按根着法拆分
./build/xq-moves <<< "FEN"                              # 输出合法着法（ICCS）
./build/xq-apply "FEN" b0c2 h9g7                        # 执行着法并输出新 FEN
./build/xq-referee "FEN" e0f0 f9e9 ...                  # 回放并给出判罚结果
```

## 独立 oracle（仅开发使用，不进入产品代码树）

### pyffish

pyffish 用于随机局面的着法生成/shallow perft 对拍：

```sh
python3 -m venv .venv
.venv/bin/pip install pyffish
.venv/bin/python tests/oracle/legal_moves_diff.py --build build
```

### Pikafish

Pikafish 用于 perft 验证和后续 `xq-arena` 的对局验证。它是 GPLv3 软件，本仓库不包含其二进制或源码；请自行下载解压到 `third_party/pikafish/`（该目录已被 git 忽略）。

已验证 Pikafish 2026-09-06 的起始局面 perft 4/5 与 `xqcore` 一致。

## 目录

```
src/core/      规则内核：棋盘、着法生成、FEN/ICCS、判罚
src/tools/     命令行工具（perft、moves、apply、referee）
tests/         单元测试、规则向量、oracle 脚本
docs/rules/    规则快照
DESIGN.md      整体设计
```

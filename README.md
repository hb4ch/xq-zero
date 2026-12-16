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
- [~] M3 对局基础设施：PGN 读写与 PGN 回放校验已实现；`Game` 抽象、self-play 轨迹格式待做
- [x] M4 `xq-arena` MVP：UCI 引擎客户端、PGN、时钟、并发、开局、统计
- [ ] M5 `xq-selfplay` 骨架

当前测试覆盖：

- 规则页 39 个棋例、FEN/ICCS、着法生成、状态往返、perft 对拍。
- 11 个假引擎集成测试：将死、循环和棋、自然限着、非法着法、无效 `bestmove`、
  引擎崩溃、时钟超时、挂死、开局、并发、错误开局拒绝。
- Pikafish 自对弈冒烟测试：生成 PGN 后逐局用 `xq-referee` 回放并核对结果与原因。

在当前环境（含 Pikafish 引擎）`ctest` 共 7 项，全部通过。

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

### 自动对弈

`xq-arena` 用两个外部 UCI 引擎自动对弈，所有着法仍由 `xq-referee` 判定：

```sh
./build/xq-arena \
  --engine A=third_party/pikafish/Pikafish-Linux-x86-64-universal \
  --engine B=third_party/pikafish/Pikafish-Linux-x86-64-universal \
  --games 2 --movetime 100 --seed 42 --pgn build/arena.pgn
```

- `--engine` 必须给两次，格式为 `NAME=COMMAND`；命令按空白拆分为可执行文件和参数，
  因此可执行文件路径暂不支持含空格。
- 默认使用 `--tc 60+0.6` 时钟；也可用 `--movetime MS` 固定每步思考时间。
- 支持 `--concurrency`、`--start-fen`、`--openings`（每行一段 ICCS 着法前缀）、
  `--log-dir`（引擎 stderr）和 `--no-color-swap`。
- 默认写入 `arena.pgn`；自定义标签记录 `RuleSet`、`TimeControl`、`Termination`、
  `Reason`、`Offender`、`EngineWhite/EngineBlack` 和 `Seed`。约定 `White`=红方、
  `Black`=黑方。
- `--seed` 目前只写入 PGN 作为元数据，尚未用于随机化引擎或开局选择。

注意：现有实现把规则判定终局的 PGN 与自动判负（超时、非法着法、崩溃）分开处理；后者
只保证已走的合法前缀可回放，不能由 `xq-referee` 复现行政判罚。这是有意的隔离，后续
轨迹格式会显式记录这些事件。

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

Pikafish 自对弈冒烟测试位于
`tests/oracle/arena_pikafish_smoke.py`，默认由 `ctest` 执行；找不到引擎时以退出码 77
报告 SKIP。

## 目录

```
src/core/      规则内核：棋盘、着法生成、FEN/ICCS、判罚
src/tools/     命令行工具（perft、moves、apply、referee）
src/uci/       POSIX UCI 引擎客户端
src/game/      PGN 模型与读写
src/arena/     xq-arena 对局调度、计时、统计
tests/         单元测试、规则向量、oracle 脚本
docs/rules/    规则快照
DESIGN.md      整体设计
```

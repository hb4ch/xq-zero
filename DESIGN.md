# 中国象棋 AlphaZero 基础设施设计

- 版本：v0.1（设计稿，待评审）
- 规则集：Pikafish《中国象棋程序竞赛规则》，修订日期 2023-11-22，标识 `pikafish-2023-11-22`
- 规则文本：https://www.pikafish.com/rule.html

## 0. 摘要

先建一个**可信的裁判内核**，再围绕它建两个前端：

1. `xq-arena`：类似 cutechess-cli 的象棋自动对弈与评测工具（UCI 引擎、计时、并发、开局、PGN、统计）。
2. `xq-selfplay`：AlphaZero 自对弈数据生成器（同一裁判、批量推理、轨迹记录、回放校验）。

组件之间唯一的规则来源是 `xqcore` 裁判库；赛程、时钟和协议都在外围。

核心原则：

- **规则版本化**：每盘棋、每份数据都带规则集标识。
- **历史进状态**：重复判罚、自然限着都依赖历史，不能只看棋盘。
- **裁判唯一权威**：选手只提交着法，绝不参与判胜负。
- **记录先于数据**：先产出可回放的原始轨迹，再由校验器转换为训练样本。
- **正确性可验证**：每一条正确性主张都有测试或独立 oracle 支撑。

## 1. 范围与非目标

本期目标（对应 M0–M5）：

- 规则内核：棋盘、着法生成、合法性、终局与规则判罚、FEN/ICCS。
- 对局模型：`Game`、计时、结果、PGN、self-play 轨迹、回放校验器。
- 对局工具：`xq-arena`（先支持两个外部 UCI 引擎 + 并发 + 计时 + PGN）。
- 自对弈骨架：`xq-selfplay`（MCTS 接口、批量推理、轨迹输出）。

非目标（暂不做）：神经网络结构与训练、棋力、GUI、中文记谱、分布式多机、开局库生成、MuZero、残局库。

贯穿约束：本仓库不复制 Pikafish 代码（GPLv3）。Pikafish/Fairy-Stockfish 只作为**外部可执行文件**或**仅用于测试的对照程序**使用，源码不进入产品代码树。

## 2. 规则契约

### 2.1 版本与冻结

- 规则集标识固定为 `pikafish-2023-11-22`。
- 在 `docs/rules/` 保存：规则页快照（或链接 + 抓取日期 + 校验和）、条款到测试的映射、与参考实现的差异记录。
- 任何对规则行为的修改都产生新版本标识，旧数据不可混用。

### 2.2 判定表

| 触发条件 | 判定 | 时机 |
|---|---|---|
| 走子后对方无合法着法 | 走子方胜（将死和困毙都算负） | 每步走完后立即 |
| 同一局面（棋子位置 + 走子方）第三次出现 | 比较循环序列内双方违规等级：长将 2 > 长捉 1 > 允许循环 0；高者负，相同判和 | 第 3 次出现时 |
| 未吃子步达到 120 | 和棋（但若同时出现将死/困毙或三局面循环，按更优先的规则） | 计数达到 120 时 |
| 子力不足和棋条件成立 | 和棋 | 每步走完后 |
| 超时 / 非法着法 / 崩溃 | 对方胜 | 赛事层（arena） |
| 超过 `max_plies` | **不是规则结果**，只是安全阀，必须标记并从训练/统计中隔离 | arena / selfplay |

规则页的“和棋”一节只列了“不存在车、马、炮、兵”的基本情形；参考实现里还有单炮/双炮等残局判和细节。这一点必须在 M2 之前与规则文本逐条对齐并写成测试，**不允许默默采用代码行为**。

### 2.3 历史相关状态

`Position` 内保存：

- 90 个格子的棋子、走子方。
- `no_capture_plies`：按规则计数的未吃子步（不是简单加法，见 2.4）。
- `check_count[2]`：当前未吃子段内双方被计入的将军步数（上限 10）。
- `ply` / 回合数。

`History` 额外保存每一步的：

- 局面 key（棋子位置 + 走子方；**不含**计数，因为规则里的“同一局面”只看位置和走子方）、着法、走子方、是否吃子、是否将军、计数快照。

要点：

- 重复不可能跨过吃子（吃子后子力不同），所以重复判罚只需要看“上次吃子之后”的窗口；但完整对局历史仍要保留给 PGN 和轨迹。
- 自然限着若中途吃子，未吃子计数和双方将军计数都清零。
- 循环判罚要识别“同一个棋子”在不同局面里的身份，因此历史必须保留着法序列，不只是 hash。
- FEN 里有 rule60 计数但没有将军计数；**仅凭一个 FEN 无法完整恢复历史**。所以协议里尽量从一开始局面发送完整着法列表。

### 2.4 实现时最容易错的几点

1. **终局优先级**：走子后先判无合法着法（将死/困毙），再判三循环，再判限着，最后判子力不足。限着达到 120 时如果同时出现将死或三循环，前者优先。子力不足与立即将死并存时，以参考实现校验后固定优先级并写测试。
2. **自然限着的将军计数**：在无吃子段内，每方最多 10 步将军计入未吃子步；超出 10 次的将军以及对手因此走的应将都不计数；吃子清零双方的计数。
3. **三循环**：必须是同一局面第 3 次出现；只判“第一次到第三次出现”之间的序列；若序列中有任何一步将军，则双方都不存在“捉”；长将要求该方序列内每一步都是将军；长捉要求存在一个对方棋子，该方每一步都捉它，而对方每一步都使它逃捉。
4. **捉的定义与例外**：包括攻击子吃子后被反吃、马/炮对车的例外、士/象对马/炮/车的例外、帅/兵不算捉、未过河兵不算被捉、同类互攻等。以规则页第 3 章和全部棋例为准。
5. **三循环的判决时机**：统一在同一局面第三次出现时（规则页明确说这与 WXF 个别棋例的结论不同，我们采用程序规则）。

### 2.5 规则测试向量

- 把规则页的棋例（FEN + 着法序列 + 预期结果）全部转成 `tests/rules_vectors/*.yaml`，注明来源。
- 补充本地边界用例：自然限着的将军计数与清零、三循环窗口起点、长将/长捉/双方长将、子力不足与将死并存、困毙、飞将、各类非法着法。
- 这些向量在 M2 必须全绿，才能生成第一份自对弈数据。

## 3. 总体架构

```
                      +--------------------------------------+
                      |                xqcore                |
                      | Position / MoveGen / History         |
                      | adjudicate / FEN / ICCS / Zobrist    |
                      +------------------+-------------------+
                                         |
             +---------------------------+---------------------------+
             |                                                       |
    +--------v---------+                                     +-------v----------+
    |     xq-arena     |                                     |   xq-selfplay    |
    | UCI client       |                                     | MCTS + evaluator |
    | clock / opening  |                                     | batched inference|
    | pairing / PGN    |                                     | trace + verify   |
    | stats / logs     |                                     +-------+----------+
    +--------+---------+                                             |
             |                                               训练（后续，不在本期）
   外部 UCI 引擎（Pikafish、xq-uci 等）
```

- `xqcore` 只依赖标准库，可被 arena、selfplay、未来训练工具复用。
- 外部引擎只能通过 UCI 接入；内部网络引擎通过 `Player` 接口接入。
- 自己的引擎日后通过 `xq-uci`（UCI server）暴露，复用同一套规则内核。

### 3.1 仓库布局

```
DESIGN.md
src/
  core/        # 类型、棋盘、着法生成、Position、History、Zobrist、FEN/ICCS
  rules/       # Ruleset 接口 + pikafish-2023-11-22 实现
  game/        # Game、Player、Clock、结果、PGN/trace 写出
  uci/         # UCI server / client
  arena/       # xq-arena
  selfplay/    # xq-selfplay（后续）
  tools/       # perft、verify、replay、fen 工具
tests/
  unit/
  perft/
  rules_vectors/
  fake_engines/    # 脚本化假引擎
  integration/
docs/
  rules/           # 规则快照摘要、条款→测试映射
python/            # 训练侧（后续）
```

## 4. 核心模型

### 4.1 Position 与 Move

- 棋盘 9×10，90 个点；ICCS 坐标：文件 a–i，行 0–9，红方在下。
- 红方先走，FEN 用 `w` 表示红方走。
- 着法 `Move{from, to}`（0..89）；外部协议用 ICCS 四字符串（如 `b0c2`、`h2e2`）。
- FEN 采用 Pikafish 约定，6 段：棋子布局、走子方、`-`、`-`、rule60 计数、回合数。起始局面：
  `rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1`

棋盘表示先用简单数组保证正确性；以后若 search 成为瓶颈再换位棋盘，规则语义不变。

### 4.2 Position 状态

```
struct Position {
    std::array<Piece, 90> board;
    Color stm;                          // 红 / 黑
    uint8_t no_capture_plies;           // 0..119（按规则计数后的值）
    std::array<uint8_t, 2> check_count; // 当前未吃子段内双方已计将军数
    uint16_t ply;                       // 从起始局面开始
};
```

`Position` 可平凡拷贝，search 每个节点持有一份；`apply_move` 只做棋盘与计数更新，不维护历史。

### 4.3 History 与判罚

```
using History = std::vector<HistoryEntry>;

std::vector<Move> legal_moves(const Position&);
bool is_legal(const Position&, Move);          // 含飞将、己方将帅安全
Position apply_move(const Position&, Move);    // 假定合法；更新 no_capture/check_count
std::optional<Outcome> adjudicate(const Position&, const History&);
```

- `adjudicate` 是纯函数，供裁判、selfplay 和测试共用。
- 判罚触发后即为终局，之后不再接受着法。
- search 内部可以为了剪枝使用更省事的重复处理，但**任何真正的三循环终局节点都必须用 `adjudicate` 的语义**；不能把“二折”当成和棋来估 value，否则训练目标会被污染。Pikafish 搜索里的 `rule_judge` 带有二折剪枝语义，不能直接照搬成我们的裁判。

### 4.4 Referee / Game

```
class Referee {
public:
    Referee(Position initial, const Ruleset&);
    const Position& position() const;
    std::vector<Move> legal_moves() const;
    Expected<void> play(Move);       // 校验合法性、更新状态、追加历史
    std::optional<Outcome> outcome() const;
    const History& history() const;
    std::string fen() const;
};
```

`Game` 持有 `Referee`、双方 `Player`、可选的 `Clock`、着法记录和事件回调。规则判定永远由 `Referee` 给出；`Player` 只返回着法。

### 4.5 结果类型

```
enum class Winner { Red, Black, Draw };

enum class EndReason {
    Checkmate, Stalemate, NaturalLimit,
    RepetitionPerpetualCheck, RepetitionPerpetualChase, RepetitionDraw,
    InsufficientMaterial,
    Timeout, IllegalMove, EngineCrash, Resign, MaxPlies
};

struct Outcome {
    Winner winner;
    EndReason reason;
    std::optional<Color> offender;   // 违规方（如长将方、超时方）
};
```

`reason` 与 `offender` 一起写入 PGN 的 `Reason` 和 `Termination` 标签。

## 5. 对局执行

### 5.1 通用流程

```
while 裁判未终局:
    side = 当前走子方
    request = 生成本步请求（当前局面 + 历史/规则信息 + 限制）
    t0 = now()
    response = player[side].choose(request)
    elapsed = now() - t0
    校验 response 合法、未超时、未崩溃
    更新 Clock，裁判 play(response.move)
    记录着法与搜索信息
```

外部引擎和内部引擎的区别只在 `Player` 的实现。事件（开始、每步、终局）统一走 `Game` 的回调，供 PGN writer、trace writer、日志使用。

### 5.2 xq-arena

- 进程模型：每局两个独立引擎进程；当前每局重新启动进程，后续可改为跨局复用（`ucinewgame`）。崩溃/挂死只影响当前局，按配置重启或放弃后续。
- 调度：N 个并发对局；每个 job =（开局/着法前缀、执红执黑、seed）。支持成对换先：同一开局下 A 红 B 黑、B 红 A 黑各一局。
- 开局：优先使用“起始局面 + 着法前缀”形式，保证历史尽可能完整；若只给 FEN，则作为新对局的初始局面（rule60 取 FEN 字段，历史为空、将军计数为 0），并在记录中注明。
- 计时：见第 6 节。
- 结果：总胜负和、分色统计；Elo/SPRT 作为可选后处理。非法着法、超时、崩溃计为对方胜，并带 reason。
- 提前判和/认输：不设 resign 和“N 步无吃子判和”等启发式；认输只在玩家对局中按规则成立，引擎对局不采用。
- 记录：默认汇总写一个 PGN 文件；各局 PGN 先在内存中生成，全部对局结束后由主线程一次性写出，避免并发写冲突。引擎 stderr 可选单独落盘（`--log-dir`）。
- 健壮性：非阻塞读管道 + 截止时间；引擎无响应、协议错乱、提前退出都要有明确处理。

### 5.3 xq-selfplay（M5 骨架）

- 每个 worker 一局，拥有独立 `Referee` 和 `Position`；所有 worker 共享一个集中式 `Evaluator`。
- evaluator 接收批量局面，返回 policy logits + value；worker 在 MCTS 内以 virtual loss / 叶子并行凑 batch。批量大小只是性能参数，不影响规则。
- 每局固定同一个网络版本（快照），不允许局中热更新；记录 net hash 和搜索配置 hash。
- 每局独立 RNG：seed 由 `hash(global_seed, game_id)` 派生；Dirichlet 噪声、温度采样、开局选择都从这里取随机数。
- 预算：以模拟次数为主；温度调度按配置（如前若干步按访问次数采样，之后取最大）。
- 终止：只按真实规则终止；`max_plies` 是安全阀，超限的对局标记 `MaxPlies` 并隔离。
- 输出：每局一份原始轨迹，交给校验器回放后再进入训练样本池。

## 6. 协议与时间模型

### 6.1 UCI 子集（外部引擎）

- 握手：发送 `uci` 等 `uciok`；`setoption`（透传配置）；`isready` 等 `readyok`；开局前发送 `ucinewgame`。
- 局面：`position fen <完整 6 段 FEN> moves <m1> <m2> ...`。始终带上从对局初始局面到当前的完整着法列表，使引擎（和裁判）能重建自然限着与重复历史。FEN 的 rule60 字段由裁判维护。
- 搜索：`go wtime <ms> btime <ms> winc <ms> binc <ms>`；当前另支持固定时间 `go movetime <ms>`，节点模式后续再加。解析 `bestmove <move> [ponder <move>]`，忽略其余部分。
- `info` 行只记录日志，不参与判定。
- 我们自己的引擎在后续阶段实现同样的 UCI server。

### 6.2 时钟

- 每方维护 `remaining_ms`、`increment_ms`。
- 从 arena 发送 `go` 开始计时，收到 `bestmove` 停止；耗时从走子方扣除。
- 若走子方剩余时间在走棋前已 ≤ 0，或走完后 ≤ 0，判负（Timeout）。走完合法着法后给走子方加 increment。
- 发给引擎的 `wtime/btime` 可减去 `move_overhead_ms`（安全余量），避免边界争议。
- 另设硬超时 `hard_timeout_ms = remaining + grace` 用于检测挂死；超时后到达的着法一律忽略。
- arena 自身语义固定并写测试；对 Pikafish 等外部引擎，具体收发值以这套语义为准。

## 7. 记录格式

### 7.1 PGN

- 标准标签：`Event, Site, Date, Round, White, Black, Result`。约定 `White` = 红方，`Black` = 黑方，并在文档中写清。
- 自定义标签：`FEN`（+`SetUp`）、`RuleSet`、`Termination`、`Reason`、`TimeControl`、红黑引擎名与版本、网络 hash、seed。
- 着法用 ICCS 坐标，带回合编号和结果 token；中文记谱以后再加。
- PGN 必须能被回放校验器重新解析并复现同一结果。

示例头部：

```
[Event "xq-arena"]
[White "Pikafish 2026-xx"]
[Black "xq-zero net-000123"]
[Result "1-0"]
[FEN "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1"]
[SetUp "1"]
[RuleSet "pikafish-2023-11-22"]
[Termination "normal"]
[Reason "checkmate"]
```

### 7.2 Self-play 轨迹

原始轨迹是唯一事实来源；训练张量由它导出。最低字段：

- `schema`（如 `xq.trace.v1`）、`game_id`、`seed`、`ruleset`、`initial_fen`。
- `engine`（名称、版本、net hash）、`config_hash`、搜索参数哈希。
- `plies[]`：每条记录 move 前的局面与历史摘要（至少 FEN、side、rule60）、root value、根节点的访问分布（以 ICCS 着法为键）、模拟次数/节点数/耗时。
- `result`：winner、reason、plies。

约定：value 和 root value 一律**从当前走子方视角**，胜 +1、和 0、负 -1。轨迹里的 policy 用着法字符串而不是网络索引，避免与具体编码耦合。

### 7.3 回放校验器

- 从 `initial_fen` 重放全部着法，逐步验证合法性和记录的规则计数。
- 核对终局原因、胜负、回合数；确认没有终局后还继续的着法。
- 检查 policy 目标：所有着法合法、概率非负且和约为 1（或访问计数可归一）。
- 检查必需元数据（规则版本、net hash、config hash）存在。
- 不合格轨迹隔离并报警；生成数据的通过率必须可统计。未通过校验的数据不得进入训练。

## 8. 测试与验证

### 8.1 外部 oracle

- **Pikafish**（固定版本）：着法生成、基础终局的对照；作为外部引擎参与对局。若需要对照规则判罚，可另建测试专用 harness 调用其规则函数，源码隔离、不进产品树，并仔细处理其搜索专用的二折语义。
- **Fairy-Stockfish / pyffish**（固定版本）：独立实现对照，用于着法生成和基础终局的一致性检查；重复/长捉规则不一定与程序规则一致，分歧不算它错。
- **规则页的全部棋例**：规范性的判罚测试向量。
- 变化发现：任何 oracle 分歧都先落成最小复现，再决定是修改实现、记录差异还是修订规则契约。

### 8.2 测试分层

| 层 | 内容 | 通过标准 |
|---|---|---|
| 解析 | FEN、ICCS 编解码、非法输入、往返 | 单元测试 + 模糊测试 |
| 着法生成 | perft 与 oracle 对拍；含炮架、马腿、象眼、九宫、飞将、过河兵等 | 指定局面深度结果一致 |
| 状态操作 | apply/undo 往返、增量与重算一致、hash 一致、非法着法拒绝 | 随机游走性质测试通过 |
| 规则判罚 | 规则页棋例 + 本地边界用例 + 随机对局差分 | 全绿；无未解释分歧 |
| 对局工具 | 假引擎覆盖各种终局、超时、非法着法、崩溃、挂死、乱输出 | 判定与 PGN 正确 |
| 数据 | PGN/轨迹回放校验 | 100% 可回放（或仅隔离并计数） |
| 确定性 | 同 seed/同配置单线程重跑一致 | 两轮一致 |
| 并发 | 多局并发压力、进程清理、无数据串线 | 长跑无泄漏/无错配 |

> perft 只验证着法生成和基本合法性，不包含重复判罚。

### 8.3 模糊测试与 CI

- 对 FEN、着法串、着法序列解析做 libFuzzer/AFL 风格的模糊测试。
- 核心库 CI 跑 ASan/UBSan；arena 另跑压力测试。
- 每个 bug 都固化为回归用例。
- 生成训练数据的流水线：规则测试不全绿、或校验器通过率异常时拒绝出数据。

## 9. 里程碑

| 里程碑 | 交付 | 完成标准 |
|---|---|---|
| M0 | 本设计 + 规则快照/条款映射 + 测试向量清单 | 规则版本与实施范围确认 |
| M1 | `xqcore` 棋盘/着法生成/FEN/ICCS/apply-undo | perft 与 oracle 一致，性质测试通过 |
| M2 | 完整判罚：限着、三循环/长将/长捉、子力不足 | 规则棋例 + 边界用例 + 差分测试全绿 |
| M3 | `Game`、PGN、轨迹格式、回放校验器 | 构造对局的记录可回放；故障被隔离 |
| M4 | `xq-arena` MVP：UCI、时钟、并发、开局、统计 | 假引擎测试全绿；Pikafish 对 Pikafish 冒烟成功 |
| M5 | `xq-selfplay` 骨架：MCTS 接口、批量推理、轨迹 | 小规模对局端到端生成并 100% 通过校验 |

M6（训练）不在本设计第一期。

实现状态（2026-12-16）：M1、M2、M4 MVP 已完成；M3 的 PGN 读写与回放已实现，
`Game` 抽象、self-play 轨迹格式和 M5 待做。分色统计、Elo/SPRT、引擎跨局复用和
`max_plies` 安全阀目前也尚未实现，放入后续对局基础设施的迭代。

## 10. 待确认的决策

1. **实现语言**：推荐 C++20（与 Pikafish 生态、性能、后续搜索一致）；Rust 也可以，设计不变。训练用 Python/PyTorch。
2. **子力不足规则**：规则文本与参考实现的细节差异如何定版（建议以规则页为准，逐条记录与参考实现的差异；必要时向上游确认）。
3. **PGN 红黑映射**：采用标准 `White`=红、`Black`=黑 并写入文档，还是使用 `Red/Black` 自定义标签。
4. **GPL 边界**：是否允许在本地测试中使用 Pikafish 源码构建测试专用 oracle（不进入产品、不分发）；我建议允许，但必须隔离。

---

## 附录 A：规则页关键条款速查

- 行棋：将/帅九宫一步；士斜一步不出九宫；象斜二不过河且塞眼；车直线；马走日蹩腿；炮直走、隔一子吃；兵未过河只向前、过河可横走。
- 将帅不能对脸；把己方将帅置于攻击下、未应将、走对方棋子等均为非法着法。
- 自然限着：连续不吃子步达 120 判和；每方将军最多计 10 步，超出部分及其应将不计；吃子清零计数。
- 重复：同一局面（位置 + 走子方）出现第三次即终局；只判循环序列；长将(2) > 长捉(1) > 允许循环(0)，高者负、同级和。
- 直接胜：将死、困毙、超时、非法着法、循环判罚。
- 和棋：无车马炮兵（及参考实现补充的炮类残局条件）、循环同级、自然限着。

## 附录 B：原因枚举到记录的映射

| EndReason | 判定方 | PGN `Reason` 示例 | `Termination` |
|---|---|---|---|
| Checkmate / Stalemate | 走子方胜 | `checkmate` / `stalemate` | normal |
| NaturalLimit | 和 | `natural_limit` | normal |
| RepetitionPerpetualCheck / Chase | 违规方负 | `repetition_perpetual_check` 等 | normal |
| RepetitionDraw | 和 | `repetition_draw` | normal |
| InsufficientMaterial | 和 | `insufficient_material` | normal |
| Timeout | 对方胜 | `timeout` | time forfeit |
| IllegalMove | 对方胜 | `illegal_move` | rules infraction |
| EngineCrash | 对方胜 | `engine_crash` | abandoned |
| Resign | 认输方负 | `resign` | normal |
| MaxPlies | 非规则结果 | `max_plies` | abandoned（标记隔离） |

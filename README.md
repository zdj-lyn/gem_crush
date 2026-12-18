# 宝石消消乐（C++ / Qt）

数据结构综合实训 专题 06。当前主版本采用 **B 的完整实现**：6×6 棋盘、带动画、特殊宝石、模式切换与排行榜。

## 构建与运行

环境：Qt 6.5 及以上（开发用 Qt 6.12.1 + MinGW 15.1.0）

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/gem_crush.exe
```

或在 Qt Creator 里直接打开根目录的 CMakeLists.txt，选择 Qt 6.12 MinGW 套件后运行。

若要把程序拷到别的机器/U 盘运行，先执行一次部署：

```bash
<Qt安装目录>/bin/windeployqt.exe build/gem_crush.exe
```

## 功能

- 6×6 棋盘，5 种宝石；交换相邻宝石，三连消除、下落补充、连锁（级联）
- 特殊宝石：横/竖 4 连消整行/整列；5 连消全场同色；L / T / 十字炸 3×3
- 逐帧动画：消除闪烁 → 下落 → 顶部补入 → 结算
- 撤销（快照栈）
- 模式切换：目标分模式（300 分通关）/ 无尽模式
- 排行榜：用户名 → 分数，保存在 exe 同目录 `records.ini`，可查看历史记录
- 死局检测：无可交换时提示/重排

## 目录结构

```
CMakeLists.txt        构建配置（Qt 6）
main.cpp              程序入口
mainwidget.h/.cpp/.ui 外壳：分数、模式下拉框、记录与历史记录
gamewidget.h/.cpp     棋盘控件：数据、算法、绘制、动画、输入全部在这里
docs/                 设计文档、缺陷表、ADR
legacy/modular/       之前 A 负责的四模块实现（BoardModel/MatchEngine/Controller/View，418 条断言）—— 仅存档，不参与构建
incoming/board_b/     组员 B 更早一版（6×6 初版），存档用
```

## 主要数据结构（答辩要点）

| 数据结构 | 用在哪 |
|---|---|
| 二维数组 `int[N][N]` | 棋盘状态；`marks[N][N]` 记录本轮待消除格 |
| 队列 `std::queue` | 待消除集合同步扩散；BFS 求线段连通分量（`analyzeGroups`） |
| 图 / BFS | 把横竖线段当作节点、共享格子连边，BFS 合并成匹配组 |
| 栈 | 撤销：`pushSnapshot` 保存棋盘/分数等快照 |
| 线性表 | `m_moveLog`、`m_scoreLog` 两张同步表，记录操作与得分 |
| 哈希表 `QHash` | 排行榜：用户名 → 最高分 |

## 与旧版的关系

`legacy/modular/` 是我们此前按四个模块拆分的实现（模块化、418 条单元测试），已被 B 版取代；
它的接口设计与测试仍在，如需对照结构或移植某段算法可以查看。

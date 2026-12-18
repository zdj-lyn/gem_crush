# 宝石消消乐 · 数据结构综合实训项目骨架

北京交通大学 计算机学院 · 专题 06 · **C++ / Qt 版本**。

四个模块按设计文档的接口契约拆开，**克隆下来就能编译、能点、能消**，之后四个人各领一块往里填。

## 快速开始

### 方式一：Qt Creator（推荐）

1. Qt Creator → 文件 → 打开文件或项目 → 选 CMakeLists.txt（或 gem_crush.pro）
2. 选一个 Desktop Qt 5.15 / Qt 6.x 的 Kit（MinGW 或 MSVC 都行）
3. Ctrl+R 运行

### 方式二：命令行 CMake

~~~bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:/Qt/6.5.0/mingw_64
cmake --build build --config Release
./build/gem_crush.exe
~~~

### 只跑核心层测试（不需要 Qt）

~~~bash
g++ -std=c++17 -O2 -Wall -Wextra -I src tests/test_core.cpp src/core/board.cpp src/core/matchengine.cpp -o build/test_core
./build/test_core
~~~

预期输出：236/236 checks passed（已在本机 MinGW 实测通过）。

## 目录结构

~~~
gem_crush/
  CMakeLists.txt        # 主构建（Qt6 优先，自动回退 Qt5）
  gem_crush.pro         # 备用构建（qmake）
  src/
    core/               # 【不依赖 Qt】纯 C++ 数据层 + 算法层
      types.h           # Pos / 宝石编码 / 邻接判定
      board.h/.cpp      # BoardModel：二维数组、交换、掉落、补充、撤销栈、存档
      matchengine.h/.cpp# MatchEngine：扫描、去重、队列级联、计分
    game/
      gamecontroller.h/.cpp  # GameController：回合状态机 + Qt 信号
    ui/
      gameview.h/.cpp        # GameView：QPainter 绘制 + 鼠标事件
    main.cpp            # 组装：视图 + 控制器 + 按钮
  tests/test_core.cpp   # 10 组单测，覆盖 4 个最低测试用例
  docs/                 # 设计文档、缺陷表、周报、ADR
~~~

## 已经能跑的功能（v0.1 骨架）

- 8×8 随机棋盘，**初始无三连 + 保证至少一步可解**
- 点击选中、相邻交换；非法交换回弹并提示
- 三连消除 → 下落 → 补充 → 再扫描，**队列驱动级联，上限 5 层**
- 计分：单格 10 分 × 连击倍数（第 n 层 ×n，封顶 ×5）
- 撤销一步、存档/读档（JSON）、新游戏、胜负判定（目标 1500 分 / 30 步）

## 接口契约对照（与分工文档一致）

| 契约 | C++ 实现 | 位置 |
|---|---|---|
| newBoard(rows, cols, types) | Board::generate(...) | board.cpp |
| canSwap(a,b) / swap(a,b) | Board::areAdjacent + 控制器 trySwap | board.cpp / gamecontroller.cpp |
| findMatches(board) | MatchEngine::findMatches | matchengine.cpp |
| collapseAndRefill(board) | Board::collapse + Board::refillEmpty | board.cpp |
| resolveCascade(board, onStep) | MatchEngine::resolveCascade（回调 CascadeEvent） | matchengine.cpp |
| render(boardView, sel) | GameView::setGrid / setSelection | gameview.cpp |
| onCellClick(pos) | GameView::cellClicked → GameController::onCellClicked | gameview.cpp |
| save() / load(path) | GameController::saveGame / loadGame | gamecontroller.cpp |

约定：坐标 (row, col) 从 0 开始；宝石编码 0=R 1=G 2=Y 3=B 4=P，-1 表示空格。

## 第 1 周怎么用这份骨架

| 时间 | 谁 | 直接用哪块 | 做完的标准 |
|---|---|---|---|
| 周一 | D | git init 推仓库，全组 clone 各跑一次 | 四个人都能看到窗口 |
| 周二 | A/B/C/D | 各自读自己的文件，把 TODO 换成计划 | 每人能说出自己模块缺什么 |
| 周三 | C | gameview.cpp：色块换贴图、加圆角阴影 | 界面看得出是宝石 |
| 周四 | B | board.cpp：接上无解检测与重排 | 连续新开 20 局都能走 |
| 周五 | D | 打 tag v0.1，录屏，发周报 | 演示 3 分钟不崩 |

## 已知限制（写进中期计划，别当 bug）

1. **动画是同步的**：resolveCascade 一口气算完，界面只在最后刷新一次。真正的逐帧动画要把级联改成 QTimer 驱动的事件序列——这是 C 在中期版本的首要任务。
2. **没有特殊宝石**（L/T 形、炸弹）：findMatches 已按坐标去重，加形状识别只需扩展它。
3. **存档只存棋盘和分数**，不存撤销历史。
4. 目标分/步数写死在 GameController::newGame，中期应移到配置文件。

## 四个人的 TODO 入口

- **A**：src/core/matchengine.cpp — 形状识别、kFall 阶段的移动明细、连击倍数调参
- **B**：src/core/board.cpp — 无解检测（hasAnyLegalMove 已写好，接上重排即可）、存档格式扩展
- **C**：src/ui/gameview.cpp — 贴图、动画、连击飘字、音效、窗口缩放
- **D**：src/game/gamecontroller.cpp + docs/ — 关卡配置、测试用例、文档与答辩材料
